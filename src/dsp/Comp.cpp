// POTAL — engine 2.0
#include "Comp.h"
#include <algorithm>
#include <complex>

namespace comp {
using dees::Svf;

static Svf::Coefs lowShelf(float fc, float q, float db, float sr) {
    const float A = std::pow(10.0f, db / 40.0f), k = 1.0f / q;
    Svf::Coefs c = Svf::base(Svf::warp(fc, sr) / std::sqrt(A), k);
    c.m0 = 1; c.m1 = k * (A - 1.0f); c.m2 = A * A - 1.0f;
    return c;
}

//      name, hint, shelf (body), low bell, mid bell, presence (Hz, dB, Q), air shelf, colour
const Mic mics[kMics] = {
    { "Grand studio",          "Statique large membrane, la référence des voix : médiums neutres, aigus fins",     90, 0.0f, 220, 0.5f, 1200, 0.0f,  7500, 2.2f, 0.7f, 11000, 1.0f, 0.10f },
    { "Lampe des années 50",   "Statique à lampe : voix grosse, chaude et devant, sans aigus agressifs",          140, 1.8f, 300, 0.6f,  900, -0.6f, 4200, 2.6f, 0.8f, 12000, -1.8f, 0.55f },
    { "Lampe aérienne",        "Statique à lampe brillant : beaucoup d'air, idéal pour les voix douces",          100, 0.0f, 400, -1.0f, 1500, 0.0f, 3500, 0.8f, 0.8f,  9500, 3.6f, 0.35f },
    { "Lampe soyeuse",         "Statique à lampe rond et lisse : calme les voix dures",                           120, 0.8f, 250, 0.8f, 1800, 0.4f, 5500, 0.6f, 0.8f, 11000, -1.0f, 0.45f },
    { "Polyvalent précis",     "Statique large membrane détaillé : clair, serré dans le bas",                       80, -0.8f, 300, -0.4f, 1500, 0.3f, 4800, 1.6f, 0.7f, 11500, 2.2f, 0.05f },
    { "Moderne brillant",      "Statique moderne, son actuel rap et pop : graves pleins, aigus en avant",           90, 1.2f, 350, -0.8f, 1000, -0.4f, 5000, 1.4f, 0.9f, 10000, 3.0f, 0.05f },
    { "Dynamique de studio",   "Dynamique large : voix épaisse et mate, parfait pour rap et voix fortes",         110, 1.2f, 420, -1.0f, 1400, 0.3f, 5200, 2.2f, 1.0f, 11000, -4.0f, 0.20f },
    { "Dynamique de scène",    "Dynamique à main : médiums francs, passe au-dessus de la musique",                   95, -3.0f, 250, 0.6f, 1000, 0.0f, 5000, 3.6f, 1.1f, 11500, -5.0f, 0.15f },
    { "Ruban",                 "Ruban : très doux, sombre et profond",                                             110, 2.2f, 300, 0.8f, 1500, 0.3f, 4000, -0.8f, 0.8f, 8000, -5.0f, 0.30f },
};

float fetAttackMs(float k) { return 0.8f * std::pow(0.02f / 0.8f, (std::clamp(k, 1.0f, 7.0f) - 1.0f) / 6.0f); }
float fetReleaseMs(float k) { return 1100.0f * std::pow(50.0f / 1100.0f, (std::clamp(k, 1.0f, 7.0f) - 1.0f) / 6.0f); }

Curve curveOf(const Params& p) {
    switch (p.model) {
        case Lampe: {
            const float thr = 4.0f - 0.52f * std::clamp(p.peakRed, 0.0f, 100.0f);
            return p.limiter ? Curve { thr, 7.0f, 0.98f } : Curve { thr, 14.0f, 0.68f };
        }
        case Transistor: {
            static const Curve c[5] = { { -12, 7, 0.75f }, { -10.5f, 5, 0.875f }, { -10.1f, 4, 0.917f }, { -9.8f, 3, 0.95f }, { -14, 12, 0.94f } };
            Curve q = c[std::clamp(p.fetRatio, 0, 4)];
            q.thr -= p.inputDb;                      // the input drives a fixed threshold
            return q;
        }
        default: return { 6.0f - 48.0f * std::clamp(p.amount, 0.0f, 1.0f), 8.0f, 1.0f - 1.0f / std::max(1.0f, p.ratio) };
    }
}

float reductionDb(float lev, const Curve& c) {
    const float over = lev - c.thr;
    if (over <= -0.5f * c.knee) return 0.0f;
    if (over >= 0.5f * c.knee) return c.slope * over;
    const float k = over + 0.5f * c.knee;
    return c.slope * k * k / (2.0f * c.knee);
}

// what a normal voice (peaks around -10 dB once calibrated) loses, mostly given back
float makeupDb(const Params& p) {
    if (!p.autoGain || !p.compOn) return 0.0f;
    const float m = std::clamp(p.mix, 0.0f, 1.0f), g = std::pow(10.0f, -reductionDb(-10.0f, curveOf(p)) / 20.0f);
    return std::min(24.0f, -17.0f * std::log10(1.0f - m + m * g));       // 85 %
}

// the microphone stage: 0..4 the wanted microphone (and closeness), 5..8 the correction of the one used
struct MicBand { int type; float hz, q, db; };       // type 0 low shelf, 1 bell, 2 high shelf
static void micBands(const Params& p, MicBand (&b)[9]) {
    const Mic& m = mics[std::clamp(p.mic, 0, kMics - 1)];
    const float a = p.micOn ? std::clamp(p.micAmount, 0.0f, 1.0f) : 0.0f, on = p.micOn ? 1.0f : 0.0f;
    b[0] = { 0, m.shelfHz * 1.6f, 0.6f, a * m.shelfDb + on * 6.0f * std::clamp(p.proximity, -1.0f, 1.0f) };
    b[1] = { 1, m.lowHz, 0.7f, a * m.lowDb };
    b[2] = { 1, m.midHz, 0.7f, a * m.midDb };
    b[3] = { 1, m.presHz, m.presQ, a * m.presDb };
    b[4] = { 2, m.airHz, 0.6f, a * m.airDb };
    b[5] = { 0, 170.0f, 0.6f, on * p.corr[0] };
    b[6] = { 1, 320.0f, 0.8f, on * p.corr[1] };
    b[7] = { 1, 4000.0f, 0.6f, on * p.corr[2] };
    b[8] = { 2, 7500.0f, 0.6f, on * p.corr[3] };
}
static Svf::Coefs bandCoefs(const MicBand& b, float db, float sr) {
    return b.type == 0 ? lowShelf(b.hz, b.q, db, sr) : b.type == 1 ? Svf::bell(b.hz, b.q, db, sr) : Svf::highShelf(b.hz, b.q, db, sr);
}
static float magDb(const Svf::Coefs& c, float hz, float sr) {
    // run the filter's transfer function: impulse response would do, this is exact
    const float g2 = c.a3 / c.a1, g = std::sqrt(g2), k = (1.0f / c.a1 - 1.0f) / g - g;
    const float w = std::tan(3.14159265f * std::min(hz, 0.49f * sr) / sr) / g;       // normalised
    const std::complex<float> s(0.0f, w), den = s * s + k * s + 1.0f;
    return 20.0f * std::log10(std::abs(c.m0 + (c.m1 * s + c.m2) / den) + 1e-9f);
}
static const float kRefHz[] = { 250.0f, 500.0f, 1000.0f, 2000.0f, 3500.0f };      // same loudness before and after
float micCurveDb(const Params& p, float hz, float sr) {
    MicBand b[9];
    micBands(p, b);
    float s = 0, ref = 0;
    for (auto& q : b) {
        const auto c = bandCoefs(q, q.db, sr);
        s += magDb(c, hz, sr);
        for (float f : kRefHz) ref += 0.2f * magDb(c, f, sr);
    }
    return s - ref;
}

void Engine::setMic(const Params& p) {
    MicBand b[9];
    micBands(p, b);
    float ref = 0;
    for (int i = 0; i < 9; ++i) {                    // the gains glide: no click when the microphone changes
        float& k = micKey[i];
        if (k < -90.0f) k = b[i].db;
        k += (b[i].db - k) * 0.01f;
        if (std::fabs(k - b[i].db) < 0.002f) k = b[i].db;
        micC[i] = bandCoefs(b[i], k, fsr);
        if (k != 0.0f) for (float f : kRefHz) ref += 0.2f * magDb(micC[i], f, fsr);
    }
    micGainT = std::pow(10.0f, -ref / 20.0f);
}

// ---------------------------------------------------------------- the microphone used
// Bands of the analysis, and the balance of a voice recorded with a good microphone in a studio, in dB
// against the middle of the voice (300 Hz and 1 kHz bands). Voices differ: only what goes past the
// tolerance is corrected.
static const float kBandHz[5] = { 130.0f, 320.0f, 1000.0f, 4000.0f, 10000.0f };
static const float kStudio[4] = { -6.0f, 6.0f, -12.0f, -17.0f }, kTol[4] = { 3.5f, 5.5f, 6.0f, 5.0f };
Verdict micCorrection(const float e[5], float corr[4]) {
    auto db = [&](int i) { return e[i]; };
    const float mid = 0.5f * (db(1) + db(2));
    const float have[4] = { db(0) - mid, db(1) - db(2), db(3) - mid, db(4) - mid };
    float off[4];
    for (int i = 0; i < 4; ++i) {
        const float d = have[i] - kStudio[i];
        off[i] = d > kTol[i] ? d - kTol[i] : d < -kTol[i] ? d + kTol[i] : 0.0f;
    }
    corr[0] = std::clamp(-off[0], -9.0f, 6.0f);
    corr[1] = std::clamp(-off[1], -5.0f, 3.0f);
    corr[2] = std::clamp(-off[2], -9.0f, 6.0f);
    corr[3] = std::clamp(-off[3], -12.0f, 8.0f);
    static const Verdict high[4] = { Boomy, Muddy, Harsh, TooBright }, low[4] = { Thin, Balanced, Dull, Dull };
    int w = 0;
    for (int i = 1; i < 4; ++i) if (std::fabs(off[i]) > std::fabs(off[w])) w = i;
    return std::fabs(off[w]) < 2.0f ? Balanced : off[w] > 0 ? high[w] : low[w];
}

void Engine::prepare(double sampleRate, int maxBlock) {
    fsr = (float) (sampleRate > 1000.0 ? sampleRate : 48000.0);
    ahead = std::max(1, (int) std::lround(0.0015f * fsr));
    int size = 1;
    while (size < ahead + 4) size <<= 1;
    for (auto& d : dl) d.assign((size_t) size, 0.0f);
    mask = size - 1;
    auto second = [&](float fc) { return Svf::base(Svf::warp(fc, fsr), 1.4142f); };
    hpC = second(90.0f); hpC.m0 = 1; hpC.m1 = -1.4142f; hpC.m2 = -1;
    dcC = second(12.0f); dcC.m0 = 1; dcC.m1 = -1.4142f; dcC.m2 = -1;
    colC = second(6000.0f); colC.m0 = 0; colC.m1 = 0; colC.m2 = 1;
    for (int i = 0; i < 5; ++i) bandC[i] = Svf::bandPass(std::min(kBandHz[i], 0.4f * fsr), 0.9f, fsr);
    soft.prepare(fsr, maxBlock);
    reset();
}

void Engine::reset() {
    for (auto& d : dl) std::fill(d.begin(), d.end(), 0.0f);
    for (int c = 0; c < 2; ++c) {
        hp[c].reset(); emph[c].reset(); body[c].reset(); dc[c].reset(); det[c] = {};
        for (auto& f : micF[c]) f.reset();
        for (auto& f : colLp[c]) f.reset();
    }
    soft.reset();
    for (auto& k : micKey) k = -99;
    pos = 0; bodyDb = emphDb = -1; fresh = true; vEnv = vuI = vuO = 0; humS = 0; colS = micColS = 0;
    grDb.store(0.0f); voiceDb.store(-100.0f);
}

void Engine::process(const float* const* in, int numIn, float* const* out, int numOut, int n, const Params& p) {
    const int chans = std::clamp(numOut, 1, 2);
    const Curve cv = curveOf(p);
    auto coef = [&](float ms) { return 1.0f - std::exp(-1.0f / (0.001f * ms * fsr)); };
    const float attMs = p.model == Lampe ? 10.0f : p.model == Transistor ? fetAttackMs(p.fetAttack) * (p.fetRatio == 4 ? 2.5f : 1.0f) : std::max(0.05f, p.attackMs);
    const float relMs = p.model == Lampe ? 80.0f : p.model == Transistor ? fetReleaseMs(p.fetRelease) : std::max(5.0f, p.releaseMs);
    const float aA = coef(attMs), aR = coef(relMs), aP = coef(20.0f), aH = coef(p.model == Lampe ? 2500.0f : 400.0f);
    const float slowLo = coef(5000.0f), slowHi = coef(500.0f), aV = coef(60.0f), aVr = coef(1500.0f);
    const bool opto = p.model == Lampe;
    const float gT = std::pow(10.0f, (makeupDb(p) + p.outDb) / 20.0f), mT = std::clamp(p.mix, 0.0f, 1.0f);
    // colour of the electronics: harmonics grow with the level, as in the units
    const float colT = opto ? 0.35f : p.model == Transistor ? (p.blue ? 0.75f : 0.22f) * (p.fetRatio == 4 ? 1.8f : 1.0f) : 0.0f;
    const float micColT = p.micOn ? 0.9f * mics[std::clamp(p.mic, 0, kMics - 1)].colour * std::clamp(p.micAmount, 0.0f, 1.0f) : 0.0f;
    const float even = opto ? 1.0f : 0.45f;
    const float eDb = opto ? 10.0f * std::clamp(p.hiFreq, 0.0f, 1.0f) : 0.0f;
    if (eDb != emphDb) { emphDb = eDb; emphC = Svf::highShelf(3000.0f, 0.6f, eDb, fsr); }
    if (fresh) { gainS = gT; mixS = mT; colS = colT; micColS = micColT; setMic(p); micGainS = micGainT; fresh = false; }
    float pkIn = 0, pkOut = 0;
    const float aVu = coef(130.0f);
    auto colour = [](float v, float drive, float ev) {
        const float q = std::clamp(v, -1.0f, 1.0f);
        return drive * (0.10f * ev * q * q - 0.09f * q * q * q);
    };

    const bool want = learn.load();
    if (want && !learning) { for (auto& e : bandE) e = 0; for (auto& f : bandF) { f[0].reset(); f[1].reset(); } bandN = 0; blockN = 0; midTop = -200; for (auto& e : blockE) e = 0; learnSeconds.store(0.0f); }
    learning = want;

    for (int i = 0; i < n; ++i) {
        if ((pos & 31) == 0) setMic(p);
        gainS += (gT - gainS) * aP;
        mixS += (mT - mixS) * aP;
        colS += (colT - colS) * aP;
        micColS += (micColT - micColS) * aP;
        micGainS += (micGainT - micGainS) * aP;
        float x[2] = { in[0][i], numIn > 1 ? in[1][i] : in[0][i] };
        pkIn = std::max(pkIn, std::max(std::fabs(x[0]), std::fabs(x[1])));
        vuI += (0.5f * (x[0] * x[0] + x[1] * x[1]) - vuI) * aVu;
        if (learning) {                              // only while the voice is there, not in the silences
            const float v = 0.5f * (x[0] + x[1]);
            float bv[5];
            for (int b = 0; b < 5; ++b) bv[b] = bandF[b][1].process(bandF[b][0].process(v, bandC[b]), bandC[b]);
            for (int b = 0; b < 5; ++b) blockE[b] += bv[b] * bv[b];
            if (++blockN >= (int) (0.012f * fsr)) {  // vowels, by slices of 12 ms averaged in dB: a few loud "s" do not decide
                float d[5];
                for (int b = 0; b < 5; ++b) { d[b] = 10.0f * std::log10(blockE[b] / (float) blockN + 1e-12f); blockE[b] = 0; }
                blockN = 0;
                const float mid = 10.0f * std::log10(std::pow(10.0f, 0.1f * d[1]) + std::pow(10.0f, 0.1f * d[2]));
                midTop = std::max(mid, midTop - 0.03f);
                if (mid > -58.0f && mid > midTop - 18.0f && mid > d[3]) { for (int b = 0; b < 5; ++b) bandE[b] += d[b]; ++bandN; }
            }
        }
        float key[2];
        for (int c = 0; c < 2; ++c) {
            float y = x[c];
            for (int b = 0; b < 9; ++b) y = micF[c][b].process(y, micC[b]);
            y *= micGainS;
            y += colour(colLp[c][0].process(y, colC), micColS, 1.0f);
            x[c] = y;
            key[c] = std::fabs(emph[c].process(hp[c].process(y, hpC), emphC));
        }
        // level of the voice: loud moments, for CALER
        const float top = std::max(key[0], key[1]);
        vEnv += (top - vEnv) * (top > vEnv ? aV : aVr);

        if (p.link) key[0] = key[1] = top;
        float g[2];
        for (int c = 0; c < 2; ++c) {
            Det& d = det[c];
            if (c == 1 && p.link) { d = det[0]; g[1] = g[0]; break; }
            const float want = p.compOn ? reductionDb(20.0f * std::log10(key[c] + 1.0e-7f) + p.calDb, cv) : 0.0f;
            if (opto) {
                d.fast = want > d.fast ? want : d.fast + (want - d.fast) * aR;
                // the cell remembers: the more it has worked, the longer the second half of the release
                const float mem = std::min(1.0f, d.hist / 6.0f);
                d.slow = want > d.slow ? d.slow + (want - d.slow) * aA : d.slow + (want - d.slow) * (slowHi + (slowLo - slowHi) * mem);
                const float t = 0.5f * (d.fast + std::min(d.slow, d.fast + 6.0f));
                d.gr += (t - d.gr) * aA;
            } else {
                const float slow = 1.0f + (p.model == Moderne ? 1.5f : 0.8f) * std::min(1.0f, d.hist / 6.0f);
                d.fast = want > d.fast ? want : d.fast + (want - d.fast) * aR / slow;
                d.slow = d.fast;
                d.gr += (d.fast - d.gr) * aA;
            }
            d.hist += (d.gr - d.hist) * aH;
            g[c] = d.gr < 1.0e-5f ? 1.0f : std::exp(-0.11512925f * d.gr);
        }
        const int rp = (pos - ahead) & mask;
        for (int c = 0; c < 2; ++c) dl[c][(size_t) pos] = x[c];
        for (int c = 0; c < chans; ++c) {
            const float v = dl[c][(size_t) rp];
            float y = v * (1.0f - mixS + mixS * g[c]) * gainS;
            y += colour(colLp[c][1].process(y, colC), colS * mixS, even);
            out[c][i] = colS + micColS > 1.0e-6f ? dc[c].process(y, dcC) : y;
        }
        // ANALOGUE: mains hum and a little noise, far below the voice, only if asked for
        const float hT = p.hum > 0 ? 1.0f : 0.0f;
        humS += (hT - humS) * aP;
        if (humS > 1.0e-4f) {
            humPh += (p.hum == 2 ? 60.0 : 50.0) / fsr;
            if (humPh >= 1.0) humPh -= 1.0;
            const float w = 6.2831853f * (float) humPh;
            for (int c = 0; c < chans; ++c) {
                rnd = rnd * 1664525u + 1013904223u;
                out[c][i] += humS * (4.0e-5f * (std::sin(w) + 0.6f * std::sin(2 * w) + 0.35f * std::sin(3 * w)) + 2.5e-5f * ((float) (rnd >> 8) / 8388608.0f - 1.0f));
            }
        }
        pos = (pos + 1) & mask;
    }
    if (!std::isfinite(vuI) || !std::isfinite(det[0].gr) || !std::isfinite(out[0][n - 1])) { reset(); for (int c = 0; c < chans; ++c) std::fill(out[c], out[c] + n, 0.0f); return; }

    if (learning && bandN > 0) {
        for (int b = 0; b < 5; ++b) learnDb[(size_t) b].store((float) (bandE[b] / (double) bandN), std::memory_order_relaxed);
        learnSeconds.store((float) bandN * 0.012f);
    }

    // ---- ADOUCISSEUR
    const float s = p.softOn ? std::clamp(p.soft, 0.0f, 1.0f) : 0.0f;
    dees::Params dp;
    dp.deessOn = dp.redeessOn = s > 0.0f;
    dp.amount = 0.6f * s;
    dp.softness = s;
    dp.clarity = 0.12f * s;
    dp.listen = p.listen;
    const float* sin[2] = { out[0], out[chans > 1 ? 1 : 0] };
    soft.process(sin, chans, out, chans, n, dp);
    if (std::fabs(bodyDb - 1.5f * s) > 1.0e-4f) { bodyDb = 1.5f * s; bodyC = Svf::bell(200.0f, 0.6f, bodyDb, fsr); }
    const bool protect = !p.listen && (p.compOn || p.outDb > 0.0f || s > 0.0f || p.micOn);
    for (int c = 0; c < chans; ++c)
        for (int i = 0; i < n; ++i) {
            float y = body[c].process(out[c][i], bodyC);
            if (p.listen) y = out[c][i];
            const float a = std::fabs(y);
            if (protect && a > 0.89f) y = std::copysign(0.89f + 0.109f * std::tanh((a - 0.89f) / 0.109f), y);
            out[c][i] = y;
            pkOut = std::max(pkOut, std::fabs(y));
            if (c == 0) vuO += (y * y - vuO) * aVu;
        }
    for (int c = 2; c < numOut; ++c) std::copy(out[1], out[1] + n, out[c]);
    grDb.store(std::max(det[0].gr, det[1].gr), std::memory_order_relaxed);
    inVu.store(10.0f * std::log10(2.0f * vuI + 1e-9f) + 18.0f, std::memory_order_relaxed);
    outVu.store(10.0f * std::log10(2.0f * vuO + 1e-9f) + 18.0f, std::memory_order_relaxed);
    voiceDb.store(20.0f * std::log10(vEnv + 1.0e-7f), std::memory_order_relaxed);
    if (pkIn > inPeak.load()) inPeak.store(pkIn);
    if (pkOut > outPeak.load()) outPeak.store(pkOut);
}

} // namespace comp
