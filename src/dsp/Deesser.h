// Diagnostic Musique Deesser — engine.
//
//   DEESSER    finds the "s", "ch", "t" by themselves: the share of very high frequencies against the
//              body of the voice, compared with what is usual for this voice (so it does not depend on
//              the level, the microphone or the singer). Only then, and only in the bands where the
//              hiss is, the highs are lowered (6 dynamic bands from 4 to 12.5 kHz), never further than
//              what sticks out: the voice does not lisp and is not muffled.
//   REDEESSER  smooths the hard highs of the whole track (2.5 to 8 kHz): a band that rises above its
//              neighbours and above its usual level is brought back, gently. The song becomes fluid.
//   CLARTE     air (high shelf at 10 kHz), held back on the hisses and on the hard moments, so the
//              clarity comes back without the sharpness.
//   ECOUTE     plays only what is taken away.
//
// Filters: state-variable (TPT) bells and shelf, safe to move while playing. Detection looks 2.5 ms
// ahead (the host is told), the gains move every 16 samples. Stereo: one detection for both channels.
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dees {

struct Params {
    bool deessOn = true;
    float amount = 0.5f;      // DEESSER 0..1
    bool redeessOn = true;
    float softness = 0.4f;    // REDEESSER 0..1
    float clarity = 0.0f;     // 0..1
    bool listen = false;      // play only what is removed
};

// state-variable filter (Simper / Zavalishin TPT): smooth to modulate
struct Svf {
    struct Coefs { float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0; };
    float ic1 = 0, ic2 = 0;
    inline float process(float v0, const Coefs& c) {
        const float v3 = v0 - ic2;
        const float v1 = c.a1 * ic1 + c.a2 * v3;
        const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
    }
    void reset() { ic1 = ic2 = 0; }
    static Coefs base(float g, float k) {
        Coefs c;
        c.a1 = 1.0f / (1.0f + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
        return c;
    }
    static float warp(float fc, float sr) { return std::tan(3.14159265f * std::min(fc, 0.45f * sr) / sr); }
    static Coefs bell(float fc, float q, float db, float sr) {
        const float A = std::pow(10.0f, db / 40.0f);
        Coefs c = base(warp(fc, sr), 1.0f / (q * A));
        c.m0 = 1; c.m1 = (1.0f / (q * A)) * (A * A - 1.0f); c.m2 = 0;
        return c;
    }
    static Coefs highShelf(float fc, float q, float db, float sr) {
        const float A = std::pow(10.0f, db / 40.0f);
        const float k = 1.0f / q;
        Coefs c = base(warp(fc, sr) * std::sqrt(A), k);
        c.m0 = A * A; c.m1 = k * (1.0f - A) * A; c.m2 = 1.0f - A * A;
        return c;
    }
    static Coefs bandPass(float fc, float q, float sr) {   // peak gain 1
        const float k = 1.0f / q;
        Coefs c = base(warp(fc, sr), k);
        c.m0 = 0; c.m1 = k; c.m2 = 0;
        return c;
    }
};

class Engine {
public:
    static constexpr int kSib = 6;      // DEESSER bands
    static constexpr int kHarsh = 6;    // REDEESSER bands
    static constexpr int kHop = 16;
    static constexpr float sibFreq[kSib] = { 4000.0f, 5000.0f, 6300.0f, 7900.0f, 10000.0f, 12500.0f };
    static constexpr float harshFreq[kHarsh] = { 2500.0f, 3150.0f, 4000.0f, 5000.0f, 6300.0f, 8000.0f };

    void prepare(double sampleRate, int maxBlock);
    void reset();
    int latencySamples() const { return lookahead; }
    void process(const float* const* in, int numIn, float* const* out, int numOut, int n, const Params& p);

    // for the display
    std::atomic<float> sibGr[kSib] {}, harshGr[kHarsh] {};   // dB of reduction now (>= 0)
    std::atomic<float> clarityDb { 0.0f };
    std::atomic<float> maxGr { 0.0f };                       // the deepest cut now (dB)
    std::atomic<float> hissNow { 0.0f };                     // 0..1: how much "s" there is now
    std::atomic<float> levelDb { -100.0f };

private:
    void control(const Params& p);
    double sr = 48000.0;
    float fsr = 48000.0f;
    int lookahead = 120;
    // delay of the audio (detection looks ahead)
    std::vector<float> dl[2];
    int dpos = 0, dmask = 0;
    // detection (mono, not delayed)
    Svf::Coefs bodyBp, sibBp[kSib], harshBp[kHarsh];
    Svf bodyF, sibF[kSib], harshF[kHarsh];
    float bodyEnv = 0, sibEnv[kSib] {}, harshEnv[kHarsh] {}, harshSlow[kHarsh] {};   // harshSlow: usual log ratio to the body
    float sibRef[kSib] {}, ratioRef = 0;     // what is usual for this voice
    bool refInit = false, harshInit = false;
    float hopAcc = 0;                        // (unused)
    int hopCount = 0;
    float att1 = 0, rel20 = 0, rel60 = 0;    // per-sample envelope coefficients
    // processing (per channel)
    Svf sibEq[2][kSib], harshEq[2][kHarsh], airEq[2];
    Svf::Coefs sibC[kSib], harshC[kHarsh], airC;
    float sibG[kSib] {}, harshG[kHarsh] {}, airG = 0;   // smoothed dB
    float hiss = 0;
    float levelEnv = 0;
};

} // namespace dees
