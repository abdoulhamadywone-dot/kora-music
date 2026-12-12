// KoraVox — basic filters & helpers (RBJ biquads, smoothing)
#pragma once
#include <cmath>
#include <algorithm>
#include <vector>

namespace koravox {

constexpr float kPi = 3.14159265358979323846f;

inline float dbToGain(float db) { return std::pow(10.0f, db * 0.05f); }
inline float gainToDb(float g) { return 20.0f * std::log10(std::max(g, 1.0e-9f)); }

// One-pole coefficient for a time constant in ms
inline float onePoleCoeff(float ms, float sr) {
    if (ms <= 0.0f) return 0.0f;
    return std::exp(-1.0f / (0.001f * ms * sr));
}

struct Biquad {
    enum Type { LowPass, HighPass, Peak, LowShelf, HighShelf, BandPass };
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;
    // cache to avoid recomputing coefficients
    int cType = -1; float cF = -1, cQ = -1, cG = -1e9f, cSr = -1;

    void reset() { z1 = z2 = 0; }

    void set(Type t, float freq, float q, float gainDb, float sr) {
        if (t == cType && freq == cF && q == cQ && gainDb == cG && sr == cSr) return;
        cType = t; cF = freq; cQ = q; cG = gainDb; cSr = sr;
        freq = std::clamp(freq, 10.0f, 0.49f * sr);
        float A = std::pow(10.0f, gainDb / 40.0f);
        float w0 = 2.0f * kPi * freq / sr;
        float cw = std::cos(w0), sw = std::sin(w0);
        float alpha = sw / (2.0f * std::max(q, 0.05f));
        float B0, B1, B2, A0, A1, A2;
        switch (t) {
            case LowPass:
                B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = (1 - cw) / 2;
                A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case HighPass:
                B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2;
                A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case BandPass:
                B0 = alpha; B1 = 0; B2 = -alpha;
                A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Peak:
                B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A;
                A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case LowShelf: {
                float sq = 2 * std::sqrt(A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + sq);
                B1 = 2 * A * ((A - 1) - (A + 1) * cw);
                B2 = A * ((A + 1) - (A - 1) * cw - sq);
                A0 = (A + 1) + (A - 1) * cw + sq;
                A1 = -2 * ((A - 1) + (A + 1) * cw);
                A2 = (A + 1) + (A - 1) * cw - sq; break; }
            case HighShelf: default: {
                float sq = 2 * std::sqrt(A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + sq);
                B1 = -2 * A * ((A - 1) + (A + 1) * cw);
                B2 = A * ((A + 1) + (A - 1) * cw - sq);
                A0 = (A + 1) - (A - 1) * cw + sq;
                A1 = 2 * ((A - 1) - (A + 1) * cw);
                A2 = (A + 1) - (A - 1) * cw - sq; break; }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }

    inline float process(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Linear ramp smoother (per sample)
struct Smoothed {
    float current = 0, target = 0, step = 0;
    int remaining = 0, rampLen = 1;
    void setRampLength(int samples) { rampLen = std::max(1, samples); }
    void reset(float v) { current = target = v; remaining = 0; step = 0; }
    void setTarget(float v) {
        if (v == target) return;
        target = v;
        remaining = rampLen;
        step = (target - current) / (float) rampLen;
    }
    inline float next() {
        if (remaining > 0) { current += step; if (--remaining == 0) current = target; }
        return current;
    }
    bool isSmoothing() const { return remaining > 0; }
};

// Smooth random LFO (value noise, cosine interpolated), output in [-1, 1]
struct SmoothNoise {
    unsigned state = 12345u;
    float a = 0, b = 0, phase = 1, inc = 0.001f;
    void seed(unsigned s) { state = s * 2654435761u + 1u; a = rnd(); b = rnd(); phase = 0; }
    float rnd() { state = state * 1664525u + 1013904223u; return ((state >> 8) & 0xFFFF) / 32767.5f - 1.0f; }
    void setRate(float hz, float sr) { inc = std::max(hz, 0.001f) / sr; }
    // advance n samples, return current value
    float advance(int n) {
        phase += inc * (float) n;
        while (phase >= 1.0f) { phase -= 1.0f; a = b; b = rnd(); }
        float t = 0.5f - 0.5f * std::cos(kPi * phase);
        return a + (b - a) * t;
    }
};

// Fractional delay line with cubic (Hermite) interpolation
struct DelayLine {
    std::vector<float> buf;
    int mask = 0, writePos = 0;
    void prepare(int maxSamples) {
        int size = 1;
        while (size < maxSamples + 8) size <<= 1;
        buf.assign((size_t) size, 0.0f);
        mask = size - 1;
        writePos = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); writePos = 0; }
    inline void push(float x) { buf[(size_t) writePos] = x; writePos = (writePos + 1) & mask; }
    // delay in samples (>= 1): 1 = the most recently pushed sample
    inline float readInt(int delay) const { return buf[(size_t) ((writePos - delay) & mask)]; }
    inline float read(float delay) const {
        delay = std::max(delay, 2.0f);
        int di = (int) delay;
        float f = delay - (float) di;
        // samples around position: y0 = d-1 (newer), y1 = d, y2 = d+1, y3 = d+2 (older)
        float ym1 = readInt(di - 1), y0 = readInt(di), y1 = readInt(di + 1), y2 = readInt(di + 2);
        float c0 = y0;
        float c1 = 0.5f * (y1 - ym1);
        float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }
};

} // namespace koravox
