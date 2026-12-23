// Diagnostic Musique Deesser — engine
#include "Deesser.h"
#include <algorithm>

namespace dees {

constexpr float Engine::sibFreq[];
constexpr float Engine::harshFreq[];

static inline float db10(float p) { return 10.0f * std::log10(p + 1.0e-20f); }

void Engine::prepare(double sampleRate, int) {
    sr = sampleRate > 1000.0 ? sampleRate : 48000.0;
    fsr = (float) sr;
    lookahead = std::max(1, (int) std::lround(0.0025 * sr));
    int size = 1;
    while (size < lookahead + 8) size <<= 1;
    for (auto& d : dl) d.assign((size_t) size, 0.0f);
    dmask = size - 1;
    bodyBp = Svf::bandPass(900.0f, 0.6f, fsr);
    for (int i = 0; i < kSib; ++i) sibBp[i] = Svf::bandPass(sibFreq[i], 1.8f, fsr);
    for (int i = 0; i < kHarsh; ++i) harshBp[i] = Svf::bandPass(harshFreq[i], 4.0f, fsr);
    att1 = 1.0f - std::exp(-1.0f / (0.0008f * fsr));
    rel20 = 1.0f - std::exp(-1.0f / (0.02f * fsr));
    rel60 = 1.0f - std::exp(-1.0f / (0.06f * fsr));
    reset();
}

void Engine::reset() {
    for (auto& d : dl) std::fill(d.begin(), d.end(), 0.0f);
    dpos = 0;
    bodyF.reset();
    for (auto& f : sibF) f.reset();
    for (auto& f : harshF) f.reset();
    bodyEnv = levelEnv = 0;
    for (int i = 0; i < kSib; ++i) { sibEnv[i] = 0; sibRef[i] = 0; sibG[i] = 0; sibC[i] = Svf::bell(sibFreq[i], 1.6f, 0.0f, fsr); }
    harshInit = false;
    for (int i = 0; i < kHarsh; ++i) { harshEnv[i] = 0; harshSlow[i] = 0; harshG[i] = 0; harshC[i] = Svf::bell(harshFreq[i], 2.2f, 0.0f, fsr); }
    airG = 0; airC = Svf::highShelf(10000.0f, 0.7f, 0.0f, fsr);
    for (int c = 0; c < 2; ++c) {
        for (auto& f : sibEq[c]) f.reset();
        for (auto& f : harshEq[c]) f.reset();
        airEq[c].reset();
    }
    ratioRef = 0; refInit = false; hopCount = 0; hiss = 0;
    for (auto& a : sibGr) a.store(0.0f);
    for (auto& a : harshGr) a.store(0.0f);
    maxGr.store(0.0f); hissNow.store(0.0f); clarityDb.store(0.0f);
}

// every 16 samples: how much "s" and how much hardness there is, and the gains that follow
void Engine::control(const Params& p) {
    const float hopT = (float) kHop / fsr;
    const float level = db10(levelEnv);
    const bool active = level > -62.0f;
    const float body = bodyEnv + 1.0e-12f;
    float sibSum = 0.0f;
    for (int i = 0; i < kSib; ++i) sibSum += sibEnv[i];
    const float ratio = sibSum / (sibSum + body);

    // what is usual for this voice: the lower part of the ratios (rise slowly, come down quickly)
    if (active) {
        const float lr = std::log(ratio + 1.0e-9f);
        if (!refInit) {
            ratioRef = lr;
            for (int i = 0; i < kSib; ++i) sibRef[i] = std::log(sibEnv[i] / body + 1.0e-9f);
            refInit = true;
        }
        const float up = 1.0f - std::exp(-hopT / 3.0f), down = 1.0f - std::exp(-hopT / 0.4f);
        ratioRef += (lr - ratioRef) * (lr > ratioRef ? up : down);
        for (int i = 0; i < kSib; ++i) {
            const float b = std::log(sibEnv[i] / body + 1.0e-9f);
            sibRef[i] += (b - sibRef[i]) * (b > sibRef[i] ? up : down);
        }
    }
    // the hiss: very high frequencies well above the usual share (3 dB: nothing, 12 dB: a clear "s")
    const float excess = refInit ? (std::log(ratio + 1.0e-9f) - ratioRef) * 4.3429448f : 0.0f;
    float d = std::clamp((excess - 3.0f) / 9.0f, 0.0f, 1.0f);
    d = active ? d * d * (3.0f - 2.0f * d) : 0.0f;
    hiss = d;

    const float aA = 1.0f - std::exp(-hopT / 0.001f);      // the cut comes in 1 ms (2.5 ms ahead of the sound)
    const float aR = 1.0f - std::exp(-hopT / 0.045f);      // and goes away in 45 ms
    const float aRh = 1.0f - std::exp(-hopT / 0.09f);
    float deepest = 0.0f;

    // ---- DEESSER: each band lowered by part of what it sticks out (never more: no lisp)
    for (int i = 0; i < kSib; ++i) {
        float target = 0.0f;
        if (p.deessOn && d > 0.0f && refInit) {
            const float bandExcess = (std::log(sibEnv[i] / body + 1.0e-9f) - sibRef[i]) * 4.3429448f;
            target = d * std::min(4.0f + 10.0f * p.amount, p.amount * std::max(0.0f, bandExcess - 2.0f));
        }
        sibG[i] += (target - sibG[i]) * (target > sibG[i] ? aA : aR);
        if (sibG[i] < 1.0e-4f) sibG[i] = 0.0f;
        // the bells overlap (about two at any frequency): each takes half, the sum is the cut
        sibC[i] = Svf::bell(sibFreq[i], 1.6f, -0.5f * sibG[i], fsr);
        sibGr[i].store(sibG[i], std::memory_order_relaxed);
        deepest = std::max(deepest, sibG[i]);
    }

    // ---- REDEESSER: a band harder than usual for this voice (against its body), or standing out of
    // its neighbours (a resonance), is brought back gently
    float hl[kHarsh];
    for (int i = 0; i < kHarsh; ++i) hl[i] = db10(harshEnv[i]);
    float harshMax = 0.0f;
    const float upH = 1.0f - std::exp(-hopT / 2.0f), downH = 1.0f - std::exp(-hopT / 1.5f);   // the usual: a slow mean
    for (int i = 0; i < kHarsh; ++i) {
        const float rel = std::log(harshEnv[i] / body + 1.0e-9f);
        if (active) {
            if (!harshInit) harshSlow[i] = rel;
            harshSlow[i] += (rel - harshSlow[i]) * (rel > harshSlow[i] ? upH : downH);
        }
        float target = 0.0f;
        if (p.redeessOn && active && p.softness > 0.0f) {
            const float nb = i == 0 ? hl[1] : i == kHarsh - 1 ? hl[kHarsh - 2] : 0.5f * (hl[i - 1] + hl[i + 1]);
            const float aboveNb = hl[i] - nb;
            const float aboveUsual = (rel - harshSlow[i]) * 4.3429448f;
            // the knob: gentle up to 50 %, firm towards 100 %
            const float k = p.softness * (0.6f + 1.0f * p.softness);
            target = std::min(9.0f, k * (std::max(0.0f, aboveUsual - 3.5f) + 0.5f * std::max(0.0f, aboveNb - 3.0f)));
            if (p.deessOn) target *= 1.0f - 0.7f * d;                         // the hisses are the DEESSER's job
        }
        harshG[i] += (target - harshG[i]) * (target > harshG[i] ? aA * 0.5f : aRh);
        if (harshG[i] < 1.0e-4f) harshG[i] = 0.0f;
        harshC[i] = Svf::bell(harshFreq[i], 2.2f, -0.7f * harshG[i], fsr);
        harshGr[i].store(harshG[i], std::memory_order_relaxed);
        harshMax = std::max(harshMax, harshG[i]);
        deepest = std::max(deepest, harshG[i]);
    }
    if (active) harshInit = true;

    // ---- CLARTE: air, held back on the hisses and the hard moments
    const float airTarget = p.clarity * 8.0f * (1.0f - d) * (1.0f - 0.6f * std::clamp(harshMax / 6.0f, 0.0f, 1.0f));
    // the air leaves at once on a hiss (3 ms, inside the 2.5 ms look-ahead) and comes back in 40 ms
    const float aAir = 1.0f - std::exp(-hopT / (airTarget < airG ? 0.003f : 0.04f));
    airG += (airTarget - airG) * aAir;
    if (std::fabs(airG) < 1.0e-4f) airG = 0.0f;
    airC = Svf::highShelf(10000.0f, 0.7f, airG, fsr);

    maxGr.store(deepest, std::memory_order_relaxed);
    hissNow.store(d, std::memory_order_relaxed);
    clarityDb.store(airG, std::memory_order_relaxed);
    levelDb.store(level, std::memory_order_relaxed);
}

void Engine::process(const float* const* in, int numIn, float* const* out, int numOut, int n, const Params& p) {
    const int chans = std::clamp(numOut, 1, 2);
    for (int s = 0; s < n; ++s) {
        const float l = in[0][s];
        const float r = numIn > 1 ? in[1][s] : l;
        const float x = numIn > 1 ? 0.5f * (l + r) : l;
        // detection, ahead of the sound
        {
            const float b = bodyF.process(x, bodyBp);
            const float pb = b * b;
            bodyEnv += (pb - bodyEnv) * (pb > bodyEnv ? att1 : rel20);
            for (int i = 0; i < kSib; ++i) {
                const float v = sibF[i].process(x, sibBp[i]);
                const float pv = v * v;
                sibEnv[i] += (pv - sibEnv[i]) * (pv > sibEnv[i] ? att1 : rel20);
            }
            for (int i = 0; i < kHarsh; ++i) {
                const float v = harshF[i].process(x, harshBp[i]);
                const float pv = v * v;
                harshEnv[i] += (pv - harshEnv[i]) * (pv > harshEnv[i] ? att1 : rel60);
            }
            const float px = x * x;
            levelEnv += (px - levelEnv) * (px > levelEnv ? att1 : rel60);
        }
        if (++hopCount >= kHop) { hopCount = 0; control(p); }
        // the sound, 2.5 ms later
        dl[0][(size_t) dpos] = l;
        dl[1][(size_t) dpos] = r;
        const int rp = (dpos - lookahead) & dmask;
        dpos = (dpos + 1) & dmask;
        for (int c = 0; c < chans; ++c) {
            const float dry = dl[(size_t) c][(size_t) rp];   // mono in: both lines hold the same sound
            float y = dry;
            for (int i = 0; i < kSib; ++i) y = sibEq[c][i].process(y, sibC[i]);
            for (int i = 0; i < kHarsh; ++i) y = harshEq[c][i].process(y, harshC[i]);
            y = airEq[c].process(y, airC);
            if (!std::isfinite(y)) { y = 0.0f; reset(); }
            out[c][s] = p.listen ? dry - y : y;
        }
        if (numOut > 2) for (int c = 2; c < numOut; ++c) out[c][s] = out[1][s];
    }
}

} // namespace dees
