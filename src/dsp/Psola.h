// KoraVox — pitch-synchronous overlap-add (PSOLA) voice engine.
//
// This is the time-domain technique used by classic hardware harmonisers and pitch correctors:
//   1. one shared analysis places a "pitch mark" on every glottal pulse of the voice
//      (one mark per period, found by normalised cross-correlation and kept centred on the
//      energy of each pulse);
//   2. every voice (corrected lead, harmonies) rebuilds the signal by overlap-adding two-period
//      grains taken at those marks, re-spaced to the new period.
// Compared with a spectral (FFT) shifter it keeps the voice's own transients and formants, has
// no phasiness, a much lower latency, and a constant, small amount of work per sample: there are
// no FFT frames computed every few blocks, so no CPU spikes (= no crackles at small buffers).
#pragma once
#include "Filters.h"
#include "Music.h"
#include "PitchDetector.h"
#include <cmath>
#include <cstdint>
#include <vector>

namespace koravox {

// ------------------------------------------------------------------ input history (absolute time)
struct InputRing {
    std::vector<float> buf;
    int64_t mask = 0, written = 0;
    void prepare(int minSize) {
        size_t n = 1;
        while ((int64_t) n < (int64_t) minSize) n <<= 1;
        buf.assign(n, 0.0f);
        mask = (int64_t) n - 1;
        written = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); written = 0; }
    void push(const float* x, int n) {
        for (int i = 0; i < n; ++i) buf[(size_t) ((written + i) & mask)] = x[i];
        written += n;
    }
    inline float at(int64_t t) const { return buf[(size_t) (t & mask)]; }
};

// ------------------------------------------------------------------ tables
// 8-tap Kaiser-windowed sinc for fractional reads, and a raised-cosine half window.
struct GrainTables {
    static constexpr int kTaps = 8, kPhases = 1024, kWin = 1024;
    std::vector<float> sinc, win;
    GrainTables() {
        sinc.assign((size_t) (kPhases + 1) * kTaps, 0.0f);
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
        const double beta = 7.0, fc = 0.94, pi = 3.14159265358979323846;
        for (int p = 0; p <= kPhases; ++p) {
            const double f = (double) p / kPhases; // value wanted at i + f; taps at i-3 .. i+4
            double c[kTaps], sum = 0;
            for (int k = 0; k < kTaps; ++k) {
                double x = (double) (k - (kTaps / 2 - 1)) - f;
                double s = std::fabs(x) < 1e-9 ? fc : std::sin(pi * fc * x) / (pi * x);
                double u = x / (kTaps / 2.0);
                double w = std::fabs(u) >= 1.0 ? 0.0 : i0(beta * std::sqrt(1.0 - u * u)) / i0(beta);
                c[k] = s * w; sum += c[k];
            }
            for (int k = 0; k < kTaps; ++k) sinc[(size_t) (p * kTaps + k)] = (float) (c[k] / sum);
        }
        win.assign((size_t) kWin + 2, 0.0f);
        for (int i = 0; i <= kWin + 1; ++i) {
            double u = std::min(1.0, (double) i / kWin);
            win[(size_t) i] = (float) (0.5 + 0.5 * std::cos(pi * u));
        }
    }
    static const GrainTables& get() { static const GrainTables t; return t; }
    inline const float* coeffs(double frac) const { return &sinc[(size_t) ((int) (frac * kPhases + 0.5) * kTaps)]; }
    inline float read(const InputRing& x, double pos) const {
        const double fl = std::floor(pos);
        const float* c = coeffs(pos - fl);
        const int64_t i = (int64_t) fl - (kTaps / 2 - 1);
        float acc = 0;
        for (int k = 0; k < kTaps; ++k) acc += c[k] * x.at(i + k);
        return acc;
    }
    inline float halfWin(double u) const { return win[(size_t) (u * kWin + 0.5)]; } // u in [0, 1]
};

// ------------------------------------------------------------------ pitch marks
struct PitchMark {
    double pos = 0;          // absolute input position (fractional samples)
    float period = 0;        // pitch period in samples (voiced marks)
    float spacing = 0;       // distance to the next mark
    float prevSpacing = 0;   // distance from the previous mark
    float advance = 0;       // re-centring included in `spacing` (spacing = period + advance)
    float midi = 0;          // pitch of this period (voiced marks)
    float clarity = 0;       // normalised correlation of the period
    bool voiced = false;
};

class MarkTracker {
public:
    static constexpr int64_t kCap = 4096; // ring of marks (several seconds)

    void prepare(double sampleRate, int detectorMaxLag) {
        sr = (float) sampleRate;
        tMin = std::max(8.0f, sr / 1100.0f);
        tMax = sr / 70.0f;
        tUnv = std::round(0.005f * sr);
        look = (int) std::ceil(1.8f * tMax) + 4;
        detLag = detectorMaxLag;
        scratch.assign((size_t) (4.0f * tMax) + 64, 0.0f);
        marks.assign((size_t) kCap, PitchMark {});
        reset();
    }
    void reset() { count = 0; voicedRun = 0; }

    int lookahead() const { return look; }     // input needed after a mark before it can be analysed
    float maxPeriod() const { return tMax; }
    float maxHalf() const { return 1.25f * tMax; }
    int64_t size() const { return count; }
    int64_t oldest() const { return count > kCap ? count - kCap + 1 : 0; }
    const PitchMark& operator[](int64_t k) const { return marks[(size_t) (k & (kCap - 1))]; }

    // Analyse every mark whose input is complete; cb(index, mark) is called once per new mark,
    // in time order. Marks never change once created.
    template <class F>
    void run(const InputRing& x, const PitchDetector& det, F&& cb) {
        const int64_t now = x.written;
        for (int guard = 0; guard < 4096; ++guard) {
            const PitchMark* prev = count > 0 ? &(*this)[count - 1] : nullptr;
            const double a = prev ? prev->pos + prev->spacing : 0.0;
            if (a + look > (double) now) break;
            PitchMark m;
            m.pos = a;
            m.prevSpacing = prev ? prev->spacing : tUnv;
            analyse(x, det, m, prev);
            marks[(size_t) (count & (kCap - 1))] = m;
            cb(count, marks[(size_t) (count & (kCap - 1))]);
            ++count;
        }
    }

private:
    void analyse(const InputRing& x, const PitchDetector& det, PitchMark& m, const PitchMark* prev) {
        const int64_t ai = (int64_t) std::llround(m.pos);
        // coarse estimate from the YIN tracker: query a time whose frames are final (deterministic)
        const PitchFrame fr = det.frameAt(ai + look - detLag - 1);
        float tYin = (fr.voiced && fr.f0 > 0) ? sr / fr.f0 : 0.0f;
        if (tYin < tMin || tYin > tMax * 1.02f) tYin = 0;
        const bool wasVoiced = prev && prev->voiced;
        const float tPrev = wasVoiced ? prev->period : 0.0f;
        m.voiced = false; m.period = 0; m.advance = 0; m.midi = 0; m.clarity = 0;
        m.spacing = tUnv;
        // (re)acquisition needs the YIN tracker to agree that the voice is pitched
        const float tRef = tPrev > 0 ? tPrev : tYin;
        if (tRef <= 0) { voicedRun = 0; return; }

        const int lagMin = (int) std::ceil(tMin), lagMax = (int) std::floor(tMax);
        int lo1 = 1, hi1 = 0, lo2 = 1, hi2 = 0;
        if (tPrev > 0) { lo1 = (int) std::floor(0.86f * tPrev); hi1 = (int) std::ceil(1.16f * tPrev); }
        if (tYin > 0 && !(tPrev > 0 && std::fabs(tYin / tPrev - 1.0f) < 0.12f)) {
            lo2 = (int) std::floor(0.8f * tYin); hi2 = (int) std::ceil(1.25f * tYin);
        }
        lo1 = std::max(lo1, lagMin); hi1 = std::min(hi1, lagMax);
        lo2 = std::max(lo2, lagMin); hi2 = std::min(hi2, lagMax);
        if (hi1 >= lo1 && hi2 >= lo2 && lo2 <= hi1 + 1 && lo1 <= hi2 + 1) { // merge overlapping ranges
            lo1 = std::min(lo1, lo2); hi1 = std::max(hi1, hi2); hi2 = lo2 - 1;
        }
        const int hiAll = std::max(hi1, hi2);
        if (hiAll < lagMin) { voicedRun = 0; return; }

        // reference window: one period centred on the mark
        const int L = std::clamp((int) std::lround(tRef), 16, lagMax);
        const int64_t w0 = ai - L / 2;
        const int span = L + hiAll + 2;
        float* s = scratch.data();
        for (int i = 0; i < span; ++i) s[i] = x.at(w0 + i);
        float e0 = 0;
        for (int i = 0; i < L; ++i) e0 += s[i] * s[i];
        if (e0 < (float) L * 1.0e-7f) { voicedRun = 0; return; } // below about -70 dBFS

        int best = -1; float bestV = -2.0f;
        auto nccAt = [&](int tau) {
            float c = 0, e = 0;
            const float* b = s + tau;
            for (int i = 0; i < L; ++i) { c += s[i] * b[i]; e += b[i] * b[i]; }
            return c / std::sqrt(e0 * e + 1e-20f);
        };
        auto scan = [&](int lo, int hi) {
            if (hi < lo) return;
            // sliding energy of the lagged window
            float e = 0;
            for (int i = 0; i < L; ++i) e += s[lo + i] * s[lo + i];
            for (int tau = lo; tau <= hi; ++tau) {
                float c = 0;
                const float* b = s + tau;
                for (int i = 0; i < L; ++i) c += s[i] * b[i];
                const float v = c / std::sqrt(e0 * e + 1e-20f);
                if (v > bestV) { bestV = v; best = tau; }
                e += s[tau + L] * s[tau + L] - s[tau] * s[tau];
                if (e < 0) e = 0;
            }
        };
        scan(lo1, hi1);
        scan(lo2, hi2);
        if (best < 0) { voicedRun = 0; return; }

        // octave guard: a strong peak at half the lag means we locked one octave too low
        if (best / 2 >= lagMin) {
            int h0 = std::max(lagMin, best / 2 - 2), h1 = std::min(lagMax, best / 2 + 2);
            int hb = -1; float hv = -2;
            for (int t = h0; t <= h1; ++t) { float v = nccAt(t); if (v > hv) { hv = v; hb = t; } }
            if (hb > 0 && hv >= 0.92f * bestV) { best = hb; bestV = hv; }
        }
        // parabolic refinement
        float tauF = (float) best;
        {
            const float c0 = nccAt(best - 1), c1 = bestV, c2 = (best + 1 <= hiAll + 1) ? nccAt(best + 1) : bestV;
            const float den = c0 + c2 - 2.0f * c1;
            if (std::fabs(den) > 1e-9f) tauF += std::clamp(0.5f * (c0 - c2) / den, -0.5f, 0.5f);
        }
        const float thresh = wasVoiced ? 0.45f : (tYin > 0 ? 0.62f : 2.0f);
        if (bestV < thresh || tauF < tMin || tauF > tMax) { voicedRun = 0; return; }

        m.voiced = true;
        m.period = tauF;
        m.clarity = bestV;
        m.midi = hzToMidi(sr / tauF);

        // keep the mark centred on the energy of the glottal pulse: circular mean of x^2 over the
        // period. Full snap on the first periods of a note, then a gentle pull (no jitter).
        double re = 0, im = 0, etot = 0;
        {
            const int P = (int) std::lround(tauF);
            const double w = 2.0 * 3.14159265358979323846 / tauF;
            const double c = std::cos(w), sn = std::sin(w);
            const int64_t p0 = ai - P / 2;
            double pr = std::cos(w * ((double) p0 - m.pos)), pi = std::sin(w * ((double) p0 - m.pos));
            for (int i = 0; i < P; ++i) {
                const double v = x.at(p0 + i);
                const double e = v * v;
                re += e * pr; im += e * pi; etot += e;
                const double nr = pr * c - pi * sn; pi = pr * sn + pi * c; pr = nr;
            }
        }
        float adv = 0;
        if (etot > 1e-20) {
            const double mag = std::sqrt(re * re + im * im) / etot;
            const float off = (float) (std::atan2(im, re) / (2.0 * 3.14159265358979323846) * tauF);
            const float pull = (voicedRun < 2 ? 1.0f : 0.15f) * (float) std::clamp((mag - 0.08) / 0.2, 0.0, 1.0);
            adv = std::clamp(pull * off, -0.5f * tauF, 0.5f * tauF);
        }
        m.advance = adv;
        m.spacing = std::clamp(tauF + adv, 0.5f * tauF, 1.25f * tMax);
        m.advance = m.spacing - tauF;
        ++voicedRun;
    }

    float sr = 48000, tMin = 44, tMax = 686, tUnv = 240;
    int look = 1240, detLag = 1320;
    int voicedRun = 0;
    int64_t count = 0;
    std::vector<PitchMark> marks;
    std::vector<float> scratch;
};

// ------------------------------------------------------------------ one synthesised voice
struct GrainControl { float shift = 0; float gain = 1; }; // semitones, linear

class GrainVoice {
public:
    void prepare(int minAccSize) {
        size_t n = 1;
        while ((int64_t) n < (int64_t) minAccSize) n <<= 1;
        acc.assign(n, 0.0f);
        amask = (int64_t) n - 1;
        reset();
    }
    void reset() { std::fill(acc.begin(), acc.end(), 0.0f); started = false; hint = 0; lateGrains = 0; }
    bool isStarted() const { return started; }
    int lateGrains = 0; // grains that had to be cut because analysis was late (should stay 0)

    // Render output samples [o, o + n) into out. ctl(k) gives the control of mark k.
    // formant: grain read speed (1 = keep formants, > 1 = formants up).
    template <class Ctl>
    void render(int64_t o, int n, const MarkTracker& mt, const InputRing& x, float formant, Ctl&& ctl, float* out) {
        const GrainTables& T = GrainTables::get();
        const int64_t count = mt.size();
        bool fresh = false;
        if (!started && count > 0) {
            int64_t k = std::max(hint, mt.oldest());
            while (k + 1 < count && mt[k].pos < (double) o) ++k;
            s = mt[k].pos; hint = k; started = true; fresh = true;
        }
        if (started) {
            const double end = (double) (o + n);
            const float sc = formant > 1.0f ? 1.0f / formant : 1.0f;
            const float maxHalf = mt.maxHalf();
            for (int guard = 0; guard < 1024; ++guard) {
                int64_t k = std::clamp(hint, mt.oldest(), count - 1);
                while (k + 1 < count && std::fabs(mt[k + 1].pos - s) <= std::fabs(mt[k].pos - s)) ++k;
                while (k > mt.oldest() && std::fabs(mt[k - 1].pos - s) < std::fabs(mt[k].pos - s)) --k;
                hint = k;
                const PitchMark& m = mt[k];
                const double lo = std::clamp(m.prevSpacing, 8.0f, maxHalf) * sc;
                const double ro = std::clamp(m.spacing, 8.0f, maxHalf) * sc;
                if (s - (double) maxHalf * sc >= end) break; // grains may start early (written ahead), never late
                const GrainControl c = ctl(k);
                const float r = m.voiced ? std::exp2(std::clamp(c.shift, -36.0f, 36.0f) / 12.0f) : 1.0f;
                const float g = c.gain / std::sqrt(r);
                if (g > 1.0e-5f) addGrain(T, x, m.pos, s, lo, ro, formant, g, o, !fresh);
                fresh = false;
                if (m.voiced) {
                    // next grain one output period later; when it moves on to later marks, add the phase
                    // correction (advance) of every mark passed, once per mark (not once per grain)
                    const double next = s + (double) (m.period / r);
                    int64_t k2 = nearest(mt, k, next);
                    double adv = 0;
                    for (int64_t i = k; i < k2; ++i) adv += (double) mt[i].advance;
                    const int64_t k3 = nearest(mt, k2, next + adv);
                    if (k3 != k2) { adv = 0; for (int64_t i = k; i < k3; ++i) adv += (double) mt[i].advance; }
                    s = next + adv;
                } else {
                    s += (double) m.spacing - 0.5 * (s - m.pos); // unvoiced: converge back onto the marks
                }
            }
        }
        for (int i = 0; i < n; ++i) {
            float& a = acc[(size_t) ((o + i) & amask)];
            out[i] = a;
            a = 0.0f;
        }
    }

private:
    // index of the mark nearest to time t, searching from mark k
    static int64_t nearest(const MarkTracker& mt, int64_t k, double t) {
        const int64_t count = mt.size();
        while (k + 1 < count && std::fabs(mt[k + 1].pos - t) <= std::fabs(mt[k].pos - t)) ++k;
        while (k > mt.oldest() && std::fabs(mt[k - 1].pos - t) < std::fabs(mt[k].pos - t)) --k;
        return k;
    }
    void addGrain(const GrainTables& T, const InputRing& x, double a, double sPos, double lo, double ro, float phi,
                  float g, int64_t o, bool countLate) {
        int64_t p0 = (int64_t) std::ceil(sPos - lo), p1 = (int64_t) std::floor(sPos + ro);
        if (p0 < o) { if (p1 >= o && countLate) ++lateGrains; p0 = o; }
        if (p1 < p0) return;
        const double invLo = 1.0 / lo, invRo = 1.0 / ro;
        if (std::fabs(phi - 1.0f) < 1.0e-6f) {
            // constant fractional offset across the grain: one set of sinc coefficients
            const double off = a - sPos;                  // input = p + off
            const double fl = std::floor(off);
            const float* c = T.coeffs(off - fl);
            const int64_t base = (int64_t) fl - (GrainTables::kTaps / 2 - 1);
            for (int64_t p = p0; p <= p1; ++p) {
                const double d = (double) p - sPos;
                const float w = d < 0 ? T.halfWin(-d * invLo) : T.halfWin(d * invRo);
                const int64_t i = p + base;
                float v = 0;
                for (int k = 0; k < GrainTables::kTaps; ++k) v += c[k] * x.at(i + k);
                acc[(size_t) (p & amask)] += g * w * v;
            }
        } else {
            for (int64_t p = p0; p <= p1; ++p) {
                const double d = (double) p - sPos;
                const float w = d < 0 ? T.halfWin(-d * invLo) : T.halfWin(d * invRo);
                acc[(size_t) (p & amask)] += g * w * T.read(x, a + d * phi);
            }
        }
    }

    std::vector<float> acc;
    int64_t amask = 0;
    bool started = false;
    double s = 0;
    int64_t hint = 0;
};

} // namespace koravox
