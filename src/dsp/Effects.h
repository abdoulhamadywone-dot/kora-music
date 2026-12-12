// KoraVox — mixing chain: EQ, de-esser, compressor, echo, reverb, limiter
#pragma once
#include "Filters.h"
#include <array>
#include <cstdint>
#include <vector>

namespace koravox {

// ---------------------------------------------------------------- EQ (stereo)
struct VocalEQ {
    Biquad hp1[2], hp2[2], low[2], mud[2], pres[2], air[2];
    float hpHz = 80, lowDb = 0, mudDb = 0, presDb = 0, airDb = 0;
    void reset() { for (int c = 0; c < 2; ++c) { hp1[c].reset(); hp2[c].reset(); low[c].reset(); mud[c].reset(); pres[c].reset(); air[c].reset(); } }
    void update(float sr) {
        for (int c = 0; c < 2; ++c) {
            hp1[c].set(Biquad::HighPass, hpHz, 0.5412f, 0, sr);
            hp2[c].set(Biquad::HighPass, hpHz, 1.3066f, 0, sr);
            low[c].set(Biquad::LowShelf, 160.0f, 0.707f, lowDb, sr);
            mud[c].set(Biquad::Peak, 320.0f, 1.0f, mudDb, sr);
            pres[c].set(Biquad::Peak, 3200.0f, 0.9f, presDb, sr);
            air[c].set(Biquad::HighShelf, 11000.0f, 0.707f, airDb, sr);
        }
    }
    inline float process(int c, float x) {
        if (hpHz > 20.5f) x = hp2[c].process(hp1[c].process(x));
        if (lowDb != 0) x = low[c].process(x);
        if (mudDb != 0) x = mud[c].process(x);
        if (presDb != 0) x = pres[c].process(x);
        if (airDb != 0) x = air[c].process(x);
        return x;
    }
};

// ---------------------------------------------------------------- De-esser (split-band, relative detection)
struct DeEsser {
    Biquad split[2], detHp;
    float envHf = 0, envFull = 0, grSmooth = 1;
    float aAtk = 0, aRel = 0, aGr = 0, sr = 48000;
    float amount = 0; // 0..1
    float lastGrDb = 0;
    void prepare(float s) {
        sr = s;
        for (auto& b : split) b.set(Biquad::HighPass, 5500.0f, 0.707f, 0, sr);
        detHp.set(Biquad::HighPass, 5000.0f, 0.707f, 0, sr);
        aAtk = onePoleCoeff(0.5f, sr); aRel = onePoleCoeff(40.0f, sr); aGr = onePoleCoeff(2.0f, sr);
        reset();
    }
    void reset() { for (auto& b : split) b.reset(); detHp.reset(); envHf = envFull = 0; grSmooth = 1; }
    inline void process(float& l, float& r) {
        if (amount <= 0.001f) { lastGrDb = 0; return; }
        float m = 0.5f * (l + r);
        float h = detHp.process(m);
        float ah = h * h, af = m * m;
        envHf = ah > envHf ? aAtk * envHf + (1 - aAtk) * ah : aRel * envHf + (1 - aRel) * ah;
        envFull = af > envFull ? aAtk * envFull + (1 - aAtk) * af : aRel * envFull + (1 - aRel) * af;
        float relDb = 10.0f * std::log10((envHf + 1e-12f) / (envFull + 1e-12f));
        float hfDb = 10.0f * std::log10(envHf + 1e-12f);
        float thr = -4.0f - 14.0f * amount;   // HF-to-full ratio above which we act
        float over = relDb - thr;
        float grDb = 0;
        if (over > 0 && hfDb > -60.0f) grDb = -std::min(over * 0.75f, 4.0f + 10.0f * amount);
        float target = dbToGain(grDb);
        grSmooth = aGr * grSmooth + (1 - aGr) * target;
        lastGrDb = gainToDb(grSmooth);
        float hl = split[0].process(l), hr = split[1].process(r);
        // complementary split: low = x - high  (perfect reconstruction when gain = 1)
        l = (l - hl) + hl * grSmooth;
        r = (r - hr) + hr * grSmooth;
    }
};

// ---------------------------------------------------------------- Compressor (stereo-linked, soft knee)
struct Compressor {
    float threshDb = -18, ratio = 3, attackMs = 10, releaseMs = 120, makeupDb = 0, kneeDb = 6;
    bool enabled = true;
    float env = 0, grDbSmooth = 0, sr = 48000, aAtk = 0, aRel = 0;
    float lastGrDb = 0;
    void prepare(float s) { sr = s; update(); reset(); }
    void reset() { env = 0; grDbSmooth = 0; }
    void update() { aAtk = onePoleCoeff(std::max(attackMs, 0.1f), sr); aRel = onePoleCoeff(std::max(releaseMs, 5.0f), sr); }
    inline float computeGr(float levelDb) const {
        float over = levelDb - threshDb;
        float slope = 1.0f - 1.0f / std::max(ratio, 1.0f);
        if (over <= -kneeDb * 0.5f) return 0.0f;
        if (over >= kneeDb * 0.5f) return -over * slope;
        float x = over + kneeDb * 0.5f;
        return -slope * x * x / (2.0f * kneeDb);
    }
    inline void process(float& l, float& r) {
        if (!enabled || ratio <= 1.001f) { lastGrDb = 0; float mk = dbToGainFast(makeupDb); l *= mk; r *= mk; return; }
        float peak = std::max(std::fabs(l), std::fabs(r));
        env = peak > env ? aAtk * env + (1 - aAtk) * peak : aRel * env + (1 - aRel) * peak;
        float gr = computeGr(gainToDb(env));
        grDbSmooth = gr; // envelope already smooths; gr is continuous thanks to soft knee
        lastGrDb = grDbSmooth;
        float g = dbToGainFast(grDbSmooth + makeupDb);
        l *= g; r *= g;
    }
    static inline float dbToGainFast(float db) { return std::exp(db * 0.11512925f); }
};

// ---------------------------------------------------------------- Tempo echo (stereo, filtered feedback)
struct Echo {
    DelayLine dl[2];
    Biquad hp[2], lp[2];
    Smoothed time;
    float sr = 48000, feedback = 0.3f, mix = 0, pingPong = 1;
    void prepare(float s) {
        sr = s;
        for (auto& d : dl) d.prepare((int) (2.1f * sr));
        for (int c = 0; c < 2; ++c) { hp[c].set(Biquad::HighPass, 250.0f, 0.707f, 0, sr); lp[c].set(Biquad::LowPass, 5500.0f, 0.707f, 0, sr); }
        time.setRampLength((int) (0.25f * sr));
        time.reset(0.375f * sr);
    }
    void reset() { for (auto& d : dl) d.clear(); for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); } }
    void setTimeSeconds(float sec) { time.setTarget(std::clamp(sec, 0.02f, 2.0f) * sr); }
    inline void process(float inL, float inR, float& outL, float& outR) {
        float d = time.next();
        float yl = dl[0].read(d), yr = dl[1].read(d);
        float fl = lp[0].process(hp[0].process(yl));
        float fr = lp[1].process(hp[1].process(yr));
        float mono = 0.5f * (inL + inR);
        // ping-pong: input enters left, feedback crosses channels
        float wl = mono + feedback * (pingPong > 0.5f ? fr : fl);
        float wr = (pingPong > 0.5f ? 0.0f : mono) + feedback * (pingPong > 0.5f ? fl : fr);
        dl[0].push(std::clamp(wl, -4.0f, 4.0f));
        dl[1].push(std::clamp(wr, -4.0f, 4.0f));
        outL = fl; outR = fr;
    }
};

// ---------------------------------------------------------------- FDN reverb (8 lines, diffused, damped)
struct Reverb {
    static constexpr int N = 8;
    float sr = 48000;
    float size = 0.5f, damping = 0.5f, width = 1.0f, preDelayMs = 20;
    DelayLine pre;
    std::array<DelayLine, N> diffLines[3];
    std::array<float, N> diffDelays[3];
    std::array<DelayLine, N> fdn;
    std::array<float, N> fdnDelays, fdnGain;
    std::array<float, N> lpState;
    float lpCoeff = 0.3f;
    std::array<SmoothNoise, N> mod;
    Biquad inHp, inLp;

    void prepare(float s) {
        sr = s;
        pre.prepare((int) (0.25f * sr));
        unsigned seed = 7;
        for (int st = 0; st < 3; ++st)
            for (int i = 0; i < N; ++i) {
                diffLines[st][(size_t) i].prepare((int) (0.06f * sr));
            }
        for (int i = 0; i < N; ++i) {
            fdn[(size_t) i].prepare((int) (0.25f * sr));
            mod[(size_t) i].seed(seed + (unsigned) i * 31u);
            mod[(size_t) i].setRate(0.3f + 0.07f * (float) i, sr);
        }
        inHp.set(Biquad::HighPass, 180.0f, 0.707f, 0, sr);
        inLp.set(Biquad::LowPass, 9000.0f, 0.707f, 0, sr);
        update();
        reset();
    }
    void reset() {
        pre.clear();
        for (int st = 0; st < 3; ++st) for (auto& d : diffLines[st]) d.clear();
        for (auto& d : fdn) d.clear();
        lpState.fill(0);
        inHp.reset(); inLp.reset();
    }
    void update() {
        // diffusion stage delays (ms ranges grow per stage)
        const float stageMs[3] = { 7.0f, 13.0f, 23.0f };
        for (int st = 0; st < 3; ++st)
            for (int i = 0; i < N; ++i) {
                float r = (float) ((i * 7 + st * 3) % N) / (float) N;
                diffDelays[st][(size_t) i] = (0.15f + 0.85f * r) * stageMs[st] * 0.001f * sr * (0.6f + 0.6f * size) + 2.0f;
            }
        static const float base[N] = { 1.000f, 1.137f, 1.271f, 1.397f, 1.533f, 1.669f, 1.811f, 1.951f };
        float roomMs = 35.0f + 70.0f * size;
        float rt60 = 0.35f + 5.5f * size * size;
        for (int i = 0; i < N; ++i) {
            fdnDelays[(size_t) i] = base[i] * roomMs * 0.001f * sr;
            float sec = fdnDelays[(size_t) i] / sr;
            fdnGain[(size_t) i] = std::pow(10.0f, -3.0f * sec / rt60);
        }
        float cutoff = 16000.0f * std::pow(0.12f, damping); // 16k .. ~1.9k
        lpCoeff = std::exp(-2.0f * kPi * cutoff / sr);
    }
    static inline void hadamard8(float* x) {
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h * 2)
                for (int j = i; j < i + h; ++j) { float a = x[j], b = x[j + h]; x[j] = a + b; x[j + h] = a - b; }
        const float s = 0.35355339f; // 1/sqrt(8)
        for (int i = 0; i < N; ++i) x[i] *= s;
    }
    inline void process(float inL, float inR, float& outL, float& outR) {
        float in = inLp.process(inHp.process(0.5f * (inL + inR)));
        pre.push(in);
        float p = preDelayMs > 0.5f ? pre.read(std::max(2.0f, preDelayMs * 0.001f * sr)) : in;
        float x[N];
        for (int i = 0; i < N; ++i) x[i] = p * ((i & 1) ? -1.0f : 1.0f);
        // diffusion: delay, shuffle/flip, hadamard
        for (int st = 0; st < 3; ++st) {
            float y[N];
            for (int i = 0; i < N; ++i) {
                auto& d = diffLines[st][(size_t) i];
                d.push(x[i]);
                y[i] = d.readInt((int) diffDelays[st][(size_t) i]);
            }
            for (int i = 0; i < N; ++i) x[i] = y[(i * 3 + st) % N] * (((i + st) % 3 == 0) ? -1.0f : 1.0f);
            hadamard8(x);
        }
        // feedback delay network with Householder mixing
        float fb[N];
        float sum = 0;
        for (int i = 0; i < N; ++i) {
            float m = mod[(size_t) i].advance(1) * 0.0012f * sr * (0.3f + size);
            float v = fdn[(size_t) i].read(fdnDelays[(size_t) i] + m);
            v *= fdnGain[(size_t) i];
            lpState[(size_t) i] = v + lpCoeff * (lpState[(size_t) i] - v);
            fb[i] = lpState[(size_t) i];
            sum += fb[i];
        }
        float h = sum * (2.0f / N);
        float l = 0, r = 0;
        for (int i = 0; i < N; ++i) {
            float o = fb[i];
            fdn[(size_t) i].push(o - h + x[i]);
            if (i & 1) r += o; else l += o;
        }
        l *= 0.5f; r *= 0.5f;
        float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width;
        outL = mid + side; outR = mid - side;
    }
};

// ---------------------------------------------------------------- Look-ahead peak limiter
// Sliding-window minimum of the required gain (allocation-free monotonic queue),
// smoothed so the gain is fully down before the peak leaves the look-ahead delay.
struct Limiter {
    int la = 64;
    float sr = 48000, ceiling = 0.944f, gain = 1, aAtk = 0, aRel = 0;
    std::vector<float> bufL, bufR;
    std::vector<int64_t> qT; std::vector<float> qG;
    int qHead = 0, qSize = 0, qCap = 0;
    int pos = 0;
    int64_t t = 0;
    float lastGrDb = 0;
    bool enabled = true;
    void prepare(float s) {
        sr = s;
        la = std::max(8, (int) std::lround(0.0015f * sr));
        bufL.assign((size_t) la, 0.0f); bufR.assign((size_t) la, 0.0f);
        qCap = la + 4; qT.assign((size_t) qCap, 0); qG.assign((size_t) qCap, 1.0f);
        aAtk = onePoleCoeff(1000.0f * (float) la / sr / 5.0f, sr);
        aRel = onePoleCoeff(80.0f, sr);
        reset();
    }
    void reset() {
        std::fill(bufL.begin(), bufL.end(), 0.0f); std::fill(bufR.begin(), bufR.end(), 0.0f);
        pos = 0; gain = 1; qHead = 0; qSize = 0; t = 0;
    }
    int latency() const { return la; }
    inline void process(float& l, float& r) {
        float peak = std::max(std::fabs(l), std::fabs(r));
        float req = (enabled && peak > ceiling) ? ceiling / peak : 1.0f;
        // push back, removing larger-or-equal values
        while (qSize > 0) {
            int back = (qHead + qSize - 1) % qCap;
            if (qG[(size_t) back] >= req) --qSize; else break;
        }
        int ins = (qHead + qSize) % qCap;
        qT[(size_t) ins] = t; qG[(size_t) ins] = req; ++qSize;
        while (qSize > 0 && qT[(size_t) qHead] < t - la) { qHead = (qHead + 1) % qCap; --qSize; }
        float target = qG[(size_t) qHead];
        gain = target < gain ? aAtk * gain + (1 - aAtk) * target : aRel * gain + (1 - aRel) * target;
        float dl = bufL[(size_t) pos], dr = bufR[(size_t) pos];
        bufL[(size_t) pos] = l; bufR[(size_t) pos] = r;
        pos = (pos + 1) % la;
        ++t;
        l = dl * gain; r = dr * gain;
        if (enabled) { // safety net, normally inactive
            l = std::clamp(l, -ceiling, ceiling);
            r = std::clamp(r, -ceiling, ceiling);
        }
        lastGrDb = gainToDb(gain);
    }
};

} // namespace koravox
