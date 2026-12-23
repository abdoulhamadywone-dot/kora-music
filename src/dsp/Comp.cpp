// Diagnostic Musique Compresseur — engine
#include "Comp.h"
#include <algorithm>

namespace comp {
using dees::Svf;

float thresholdDb(float amount) { return 6.0f - 48.0f * std::clamp(amount, 0.0f, 1.0f); }

float reductionDb(float lev, float thr, float ratio) {
    const float knee = 8.0f, over = lev - thr, slope = 1.0f - 1.0f / std::max(1.0f, ratio);
    if (over <= -0.5f * knee) return 0.0f;
    if (over >= 0.5f * knee) return slope * over;
    const float k = over + 0.5f * knee;
    return slope * k * k / (2.0f * knee);
}

// what a normal voice (peaks around -10 dB) loses, mostly given back
float makeupDb(const Params& p) {
    if (!p.autoGain || !p.compOn) return 0.0f;
    return std::min(18.0f, 0.85f * std::clamp(p.mix, 0.0f, 1.0f) * reductionDb(-10.0f, thresholdDb(p.amount), p.ratio));
}

void Engine::prepare(double sampleRate, int maxBlock) {
    fsr = (float) (sampleRate > 1000.0 ? sampleRate : 48000.0);
    ahead = std::max(1, (int) std::lround(0.0015f * fsr));
    int size = 1;
    while (size < ahead + 4) size <<= 1;
    for (auto& d : dl) d.assign((size_t) size, 0.0f);
    mask = size - 1;
    hpC = Svf::base(Svf::warp(90.0f, fsr), 1.4142f);
    hpC.m0 = 1; hpC.m1 = -1.4142f; hpC.m2 = -1;
    soft.prepare(fsr, maxBlock);
    reset();
}

void Engine::reset() {
    for (auto& d : dl) std::fill(d.begin(), d.end(), 0.0f);
    for (int c = 0; c < 2; ++c) { hp[c].reset(); body[c].reset(); }
    soft.reset();
    pos = 0; env = gr = avg = 0; bodyDb = -1; fresh = true;
    grDb.store(0.0f);
}

void Engine::process(const float* const* in, int numIn, float* const* out, int numOut, int n, const Params& p) {
    const int chans = std::clamp(numOut, 1, 2);
    const float thr = thresholdDb(p.amount);
    const float aA = 1.0f - std::exp(-1.0f / (0.001f * std::max(0.05f, p.attackMs) * fsr));
    const float aR = 1.0f - std::exp(-1.0f / (0.001f * std::max(5.0f, p.releaseMs) * fsr));
    const float aAvg = 1.0f - std::exp(-1.0f / (0.4f * fsr)), aP = 1.0f - std::exp(-1.0f / (0.02f * fsr));
    const float gT = std::pow(10.0f, (makeupDb(p) + p.outDb) / 20.0f), mT = std::clamp(p.mix, 0.0f, 1.0f);
    if (fresh) { gainS = gT; mixS = mT; fresh = false; }
    float pkIn = 0, pkOut = 0;

    for (int i = 0; i < n; ++i) {
        const float x[2] = { in[0][i], numIn > 1 ? in[1][i] : in[0][i] };
        const float d = std::max(std::fabs(hp[0].process(x[0], hpC)), std::fabs(hp[1].process(x[1], hpC)));
        const float want = p.compOn ? reductionDb(20.0f * std::log10(d + 1.0e-7f), thr, p.ratio) : 0.0f;
        // release first (peaks held, then let go), attack after: smooth, without ripple
        const float slow = 1.0f + 1.5f * std::min(1.0f, avg / 6.0f);
        env = want > env ? want : env + (want - env) * aR / slow;
        gr += (env - gr) * aA;
        avg += (gr - avg) * aAvg;
        gainS += (gT - gainS) * aP;
        mixS += (mT - mixS) * aP;
        const float g = gr < 1.0e-5f ? 1.0f : std::exp(-0.11512925f * gr);
        const float k = (1.0f - mixS + mixS * g) * gainS;
        const int rp = (pos - ahead) & mask;
        for (int c = 0; c < 2; ++c) dl[c][(size_t) pos] = x[c];
        for (int c = 0; c < chans; ++c) out[c][i] = dl[c][(size_t) rp] * k;
        pos = (pos + 1) & mask;
        pkIn = std::max(pkIn, std::max(std::fabs(x[0]), std::fabs(x[1])));
    }
    if (!std::isfinite(gr) || !std::isfinite(env)) { reset(); for (int c = 0; c < chans; ++c) std::fill(out[c], out[c] + n, 0.0f); return; }

    // ---- ADOUCISSEUR
    const float s = p.softOn ? std::clamp(p.soft, 0.0f, 1.0f) : 0.0f;
    dees::Params dp;
    dp.deessOn = dp.redeessOn = s > 0.0f;
    dp.amount = 0.6f * s;
    dp.softness = s;
    dp.clarity = 0.12f * s;                       // keeps the voice open
    dp.listen = p.listen;
    const float* sin[2] = { out[0], out[chans > 1 ? 1 : 0] };
    soft.process(sin, chans, out, chans, n, dp);
    if (std::fabs(bodyDb - 1.5f * s) > 1.0e-4f) { bodyDb = 1.5f * s; bodyC = Svf::bell(200.0f, 0.6f, bodyDb, fsr); }
    const bool protect = !p.listen && ((p.compOn && p.amount > 0.0f) || p.outDb > 0.0f || s > 0.0f);
    for (int c = 0; c < chans; ++c)
        for (int i = 0; i < n; ++i) {
            float y = body[c].process(out[c][i], bodyC);
            if (p.listen) y = out[c][i];
            const float a = std::fabs(y);
            if (protect && a > 0.89f) y = std::copysign(0.89f + 0.109f * std::tanh((a - 0.89f) / 0.109f), y);
            out[c][i] = y;
            pkOut = std::max(pkOut, std::fabs(y));
        }
    for (int c = 2; c < numOut; ++c) std::copy(out[1], out[1] + n, out[c]);
    grDb.store(gr, std::memory_order_relaxed);
    if (pkIn > inPeak.load()) inPeak.store(pkIn);
    if (pkOut > outPeak.load()) outPeak.store(pkOut);
}

} // namespace comp
