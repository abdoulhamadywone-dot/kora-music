// KoraVox — voice smoothing (since 1.4.0)
//   ResonanceSuppressor  "Lissage"  : dynamic, frequency-selective cuts of harsh resonances
//   Leveler              "Niveleur" : slow gain riding that evens out the level of the phrases
//   Velvet               "Velours"  : soft, level-independent tube-style warmth + softened top
// All three work in the time domain with no added latency, and every gain they apply is
// smoothed, so they never click.
#pragma once
#include "Filters.h"
#include <array>
#include <cmath>

namespace koravox {

// ---------------------------------------------------------------- Lissage (anti-resonances)
// The voice is watched by 21 detectors a quarter of an octave apart, from 500 Hz to 16 kHz. Each
// detector is half an octave wide (4th-order band-pass): wide enough to average over several
// harmonics of the singing voice, so the harmonics themselves are never taken for resonances, and
// steep enough that a strong peak does not leak into its neighbours. For each band from 1 kHz to
// 8 kHz (where harshness lives), a straight line is fitted through the detectors three and four
// steps away on each side: that line is the natural slope of the voice there. A band that rises
// clearly above it is a resonance, and a peaking cut at that band follows it, by up to `amount` x
// 12 dB. Steady, even spectra are not touched; the cuts come and go with the resonances.
// `finesse` sets how narrow the cuts are. No latency is added.
struct ResonanceSuppressor {
    static constexpr int kDet = 21;          // detectors, 500 Hz .. 16 kHz
    static constexpr int kFirstCut = 4;      // first band that can be cut: 1 kHz
    static constexpr int kBands = 13;        // bands that can be cut: 1 kHz .. 8 kHz
    float amount = 0.0f;     // 0..1 depth
    float finesse = 0.5f;    // 0..1 broad cuts (Q 1.5) .. precise cuts (Q 5)

    void prepare(float sampleRate) {
        sr = sampleRate;
        aAtk = onePoleCoeff(3.0f, sr);
        aRel = onePoleCoeff(80.0f, sr);
        gAtk = std::exp(-1.0f / (0.001f * 6.0f * sr / (float) kUpdate));   // a cut grows in about 6 ms
        gRel = std::exp(-1.0f / (0.001f * 60.0f * sr / (float) kUpdate));  // and lets go in about 60 ms
        for (int j = 0; j < kDet; ++j) {
            const float f = std::min(detHz(j), 0.45f * sr);
            det[(size_t) j].set(Biquad::BandPass, f, kDetQ, 0, sr);
            det2[(size_t) j].set(Biquad::BandPass, f, kDetQ, 0, sr);
            valid[(size_t) j] = detHz(j) < 0.45f * sr;
        }
        lastQ = -1.0f;
        reset();
    }
    void reset() {
        for (auto& b : det) b.reset();
        for (auto& b : det2) b.reset();
        for (auto& c : cut) for (auto& b : c) b.reset();
        env.fill(1e-10f);
        gainDb.fill(0.0f);
        counter = 0;
        active = false;
        idle = true;
        inChain.fill(false);
        lastGrDb = 0.0f;
        updateShape();
    }
    // largest cut being applied (dB, <= 0) — for the meter
    float lastGrDb = 0.0f;
    float bandCutDb(int k) const { return gainDb[(size_t) std::clamp(k, 0, kBands - 1)]; }
    static float bandHz(int k) { return detHz(k + kFirstCut); }

    inline void process(float& l, float& r) {
        if (amount <= 0.001f && ! active) { lastGrDb = 0.0f; idle = true; return; }
        if (idle) {                                         // waking up: forget what was heard before
            idle = false;
            for (auto& d : det) d.reset();
            for (auto& d : det2) d.reset();
            env.fill(1e-10f);
            counter = 0;
            warm = 0;
        }
        const float m = 0.5f * (l + r);
        for (int j = 0; j < kDet; ++j) {
            const float y = det2[(size_t) j].process(det[(size_t) j].process(m));
            const float p = y * y;
            float& e = env[(size_t) j];
            e = p > e ? aAtk * e + (1 - aAtk) * p : aRel * e + (1 - aRel) * p;
        }
        if (++counter >= kUpdate) { counter = 0; update(); }
        if (! active) return;
        for (int k = 0; k < kBands; ++k) {
            if (gainDb[(size_t) k] > -0.01f) { inChain[(size_t) k] = false; continue; }
            if (! inChain[(size_t) k]) {                    // a cut starts: start its filter from rest
                inChain[(size_t) k] = true;
                cut[0][(size_t) k].reset(); cut[1][(size_t) k].reset();
            }
            l = cut[0][(size_t) k].process(l);
            r = cut[1][(size_t) k].process(r);
        }
    }

private:
    static constexpr int kUpdate = 16;
    static constexpr float kDetQ = 1.85f;   // per stage: about half an octave for the 4th-order detector
    static float detHz(int j) { return 500.0f * std::pow(2.0f, 0.25f * (float) j); }

    void updateShape() {                     // cut width follows `finesse`
        const float q = 1.5f * std::pow(5.0f / 1.5f, std::clamp(finesse, 0.0f, 1.0f));
        if (std::fabs(q - lastQ) < 1e-3f) return;
        lastQ = q;
        for (int k = 0; k < kBands; ++k) {
            const float w0 = 2.0f * kPi * std::min(bandHz(k), 0.45f * sr) / sr;
            cw[(size_t) k] = std::cos(w0);
            alpha[(size_t) k] = std::sin(w0) / (2.0f * q);
        }
        applyCoefficients(true);
    }

    void update() {
        updateShape();
        if (warm < 8) { ++warm; return; }                   // let the detectors settle after waking
        std::array<float, kDet> db {};
        for (int j = 0; j < kDet; ++j) db[(size_t) j] = 10.0f * std::log10(env[(size_t) j] + 1e-12f);
        const float amt = std::clamp(amount, 0.0f, 1.0f);
        const float maxCut = 12.0f * amt;
        const float thr = 6.0f - 4.0f * amt;                // how far above the natural slope counts
        const float ratio = 0.6f + 0.4f * amt;
        bool any = false;
        float worst = 0.0f;
        for (int k = 0; k < kBands; ++k) {
            const int j0 = k + kFirstCut;
            // least-squares line through the neighbourhood (offsets -4 -3 +3 +4, those that exist)
            float sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
            for (int o : { -4, -3, 3, 4 }) {
                const int j = j0 + o;
                if (j < 0 || j >= kDet || ! valid[(size_t) j]) continue;
                sx += (float) o; sy += db[(size_t) j]; sxx += (float) (o * o); sxy += (float) o * db[(size_t) j]; ++n;
            }
            float target = 0.0f;
            if (n >= 2 && valid[(size_t) j0] && db[(size_t) j0] > -70.0f) {
                const float den = (float) n * sxx - sx * sx;
                const float ref = den > 1e-6f ? (sy * sxx - sx * sxy) / den : sy / (float) n;  // line at offset 0
                const float over = db[(size_t) j0] - ref - thr;
                if (over > 0.0f) target = -std::min(maxCut, ratio * over);
            }
            float& g = gainDb[(size_t) k];
            g = target < g ? gAtk * g + (1 - gAtk) * target : gRel * g + (1 - gRel) * target;
            if (g > -0.01f && target == 0.0f) g = 0.0f;
            if (g < -0.01f) any = true;
            worst = std::min(worst, g);
        }
        active = any;
        lastGrDb = worst;
        applyCoefficients(false);
    }

    void applyCoefficients(bool all) {
        for (int k = 0; k < kBands; ++k) {
            const float g = gainDb[(size_t) k];
            if (! all && g > -0.01f) continue;
            const float A = std::pow(10.0f, g / 40.0f);
            const float al = alpha[(size_t) k], c = cw[(size_t) k];
            const float a0 = 1.0f + al / A;
            const float b0 = (1.0f + al * A) / a0, b1 = -2.0f * c / a0, b2 = (1.0f - al * A) / a0;
            const float a1 = -2.0f * c / a0, a2 = (1.0f - al / A) / a0;
            for (int ch = 0; ch < 2; ++ch) {
                auto& b = cut[(size_t) ch][(size_t) k];
                b.b0 = b0; b.b1 = b1; b.b2 = b2; b.a1 = a1; b.a2 = a2;
            }
        }
    }

    float sr = 48000.0f, aAtk = 0, aRel = 0, gAtk = 0, gRel = 0, lastQ = -1.0f;
    std::array<Biquad, kDet> det, det2;
    std::array<std::array<Biquad, kBands>, 2> cut;
    std::array<float, kDet> env {};
    std::array<bool, kDet> valid {};
    std::array<float, kBands> gainDb {}, cw {}, alpha {};
    std::array<bool, kBands> inChain {};
    int counter = 0, warm = 0;
    bool active = false, idle = true;
};

// ---------------------------------------------------------------- Niveleur (vocal rider)
// Compares the level of the singing (300 ms, measured only while the voice is there, quicker at the
// start of a phrase) with its own long-term level (power average over about 4 s of singing, quicker
// while the first phrases are heard) and slowly rides the gain towards it:
// quiet phrases come up, loud ones go down, before the compressor, and the overall level stays
// where it was (up to +6 dB / -9 dB). The fading end of a note is never lifted, and in the pauses
// the gain holds briefly (between words), then any boost lets go, so breaths, room tone and noise
// are never pushed up. The gain moves smoothly, sample by sample.
struct Leveler {
    float amount = 0.0f; // 0..1
    float lastGainDb = 0.0f;

    void prepare(float sampleRate) {
        sr = sampleRate;
        aFast = onePoleCoeff(40.0f, sr);
        aShort = onePoleCoeff(40.0f, sr);
        aGain = std::pow(onePoleCoeff(180.0f, sr), (float) kUpdate);
        aRelax = std::pow(onePoleCoeff(100.0f, sr), (float) kUpdate);
        holdUpdates = (int) (0.06f * sr / (float) kUpdate);
        msPerUpdate = 1000.0f * (float) kUpdate / sr;
        reset();
    }
    void reset() {
        fastP = shortP = 0; longP = -1.0f; gDb = 0; lastGainDb = 0; g = 1.0f; gStep = 0;
        counter = 0; hold = 0; voiced = false; runMs = 0; sungMs = 0;
    }

    inline void process(float& l, float& r) {
        const float p = 0.5f * (l * l + r * r);
        fastP = aFast * fastP + (1 - aFast) * p;
        if (voiced) shortP = aShort * shortP + (1 - aShort) * p;   // the level of the singing only
        if ((counter++ & (kUpdate - 1)) == 0) update();
        g += gStep;
        l *= g; r *= g;
    }

private:
    static constexpr unsigned kUpdate = 16;
    void update() {
        const float amt = std::clamp(amount, 0.0f, 1.0f);
        const float fDb = 10.0f * std::log10(fastP + 1e-12f);
        const float longDb = longP < 0.0f ? fDb : 10.0f * std::log10(longP + 1e-12f);
        voiced = fDb > -55.0f && fDb > longDb - 25.0f;
        float target = gDb, coeff = aGain;
        if (voiced) {
            if (shortP <= 0.0f) shortP = fastP;
            if (longP < 0.0f) longP = shortP;                       // the first phrase sets the reference
            // the windows grow with what has been heard: 40 -> 300 ms in a phrase, 0.3 -> 4 s overall
            runMs = std::min(runMs + msPerUpdate, 300.0f);
            sungMs = std::min(sungMs + msPerUpdate, 4000.0f);
            aShort = std::exp(-1.0f / (0.001f * std::max(40.0f, runMs) * sr));
            const float aLong = std::exp(-(float) kUpdate / (0.001f * std::max(300.0f, sungMs) * sr));
            const float sDb = 10.0f * std::log10(shortP + 1e-12f);
            if (fDb < sDb - 6.0f) {
                // the end of a note fading away: hold, never lift a tail
            } else {
                if (sDb > longDb - 20.0f) longP = aLong * longP + (1 - aLong) * shortP;
                const float sure = std::min(1.0f, sungMs / 1500.0f);    // eases in over the first phrase
                target = std::clamp((longDb - sDb) * 0.85f * amt * sure, -9.0f * amt, 6.0f * amt);
            }
            hold = holdUpdates;
        } else if (hold > 0) {
            --hold;                                                 // a gap between words: hold
        } else {
            runMs = 0.0f;                                           // a pause: the next phrase is measured afresh
            if (gDb > 0.0f) { target = 0.0f; coeff = aRelax; }      // and any boost lets go
        }
        if (amt <= 0.001f) { target = 0.0f; coeff = aGain; }
        gDb = coeff * gDb + (1 - coeff) * target;
        if (std::fabs(gDb) < 1e-4f && target == 0.0f) gDb = 0.0f;
        lastGainDb = gDb;
        gStep = (dbToGain(gDb) - g) / (float) kUpdate;              // glide there over the next 16 samples
    }
    float sr = 48000.0f, aFast = 0, aShort = 0, aGain = 0, aRelax = 0, msPerUpdate = 0.33f, runMs = 0, sungMs = 0;
    float fastP = 0, shortP = 0, longP = -1.0f, gDb = 0, g = 1.0f, gStep = 0;
    unsigned counter = 0;
    int hold = 0, holdUpdates = 0;
    bool voiced = false;
};

// ---------------------------------------------------------------- Velours (velvet warmth)
// y = x + env * (a v^2 - b v^3), v = xl / env: mostly 2nd harmonic (tube-like warmth) with a
// little 3rd, the same amount whatever the singing level (env is a peak follower, |v| <= 1, so
// nothing ever clips). A polynomial only creates 2nd and 3rd harmonics; the harmonics are made
// from the body of the voice only (xl, low-passed at 5 kHz) and what is added is low-passed again
// at 9 kHz, so nothing folds back from the very top. A gentle shelf then softens the top
// (-2.5 dB above 7 kHz at 100 %).
struct Velvet {
    float amount = 0.0f; // 0..1

    void prepare(float sampleRate) {
        sr = sampleRate;
        aEnvRel = onePoleCoeff(250.0f, sr);
        dcA = std::exp(-2.0f * kPi * 12.0f / sr);
        for (int c = 0; c < 2; ++c) {
            body[c].set(Biquad::LowPass, std::min(5000.0f, 0.4f * sr), 0.7071f, 0, sr);
            post[c].set(Biquad::LowPass, std::min(9000.0f, 0.4f * sr), 0.7071f, 0, sr);
        }
        mix.setRampLength((int) (0.03f * sr));
        mix.reset(0.0f);
        lastShelf = 1.0f;
        reset();
    }
    void reset() {
        env = 0.0f;
        for (int c = 0; c < 2; ++c) { shelf[c].reset(); body[c].reset(); post[c].reset(); dcX[c] = dcY[c] = 0.0f; }
        mix.reset(std::clamp(amount, 0.0f, 1.0f));
        idle = true;
        lastShelf = -1.0f;
        updateShelf();
    }

    inline void process(float& l, float& r) {
        mix.setTarget(std::clamp(amount, 0.0f, 1.0f));
        const float a = mix.next();
        if (a <= 0.0005f && ! mix.isSmoothing()) { idle = true; return; }
        if (idle) {                       // waking up: the shelf is flat and nothing has been added yet
            idle = false;
            for (int c = 0; c < 2; ++c) { shelf[c].reset(); body[c].reset(); post[c].reset(); dcX[c] = dcY[c] = 0.0f; }
            env = 0.0f;
            lastShelf = -1.0f;
            updateShelf();
        }
        if ((++counter & 63) == 0) updateShelf();
        // peak follower with instant attack: |x| <= env always, so f() never clips
        const float xl[2] = { body[0].process(l), body[1].process(r) };
        const float pk = std::max(std::max(std::fabs(l), std::fabs(r)), std::max(std::fabs(xl[0]), std::fabs(xl[1])));
        env = pk > env ? pk : aEnvRel * env + (1 - aEnvRel) * pk;
        const float e = std::max(env, 1.0e-6f);
        const float h2 = 0.16f * a, h3 = 0.07f * a;
        float* ch[2] = { &l, &r };
        for (int c = 0; c < 2; ++c) {
            const float x = *ch[c];
            const float v = xl[c] / e;
            const float added = post[c].process(e * (h2 * v * v - h3 * v * v * v));
            // the even harmonic brings a slow offset: high-pass only what was added
            const float d = added - dcX[c] + dcA * dcY[c];
            dcX[c] = added; dcY[c] = d;
            *ch[c] = shelf[c].process(x + d);
        }
    }

private:
    void updateShelf() {
        const float g = -2.5f * mix.current;
        if (std::fabs(g - lastShelf) < 0.02f) return;
        lastShelf = g;
        for (auto& b : shelf) b.set(Biquad::HighShelf, 7000.0f, 0.6f, g, sr);
    }
    float sr = 48000.0f, aEnvRel = 0, env = 0, dcA = 0.999f, lastShelf = 1.0f;
    float dcX[2] {}, dcY[2] {};
    Biquad shelf[2], body[2], post[2];
    Smoothed mix;
    unsigned counter = 0;
    bool idle = true;
};

} // namespace koravox
