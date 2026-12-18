// Koddé e Kossam — modulators: M1 / M2 (LFO or 16-step sequence), AM (follows the voice's level),
// PT (follows the sung pitch). Each one moves one control (pitch, formant, mix, choir, vocoder).
//
// The LFOs and sequences are functions of TIME (sample position, or beats when synced to the
// host tempo), not of how many blocks were processed: a modulation lands on the same syllable on
// every pass, whatever the buffer size, and the value used for a grain is the value at the moment
// that grain will be heard.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace kossam {

enum class ModTarget { None = 0, Pitch, Formant, Mix, Choir, Vocoder, Count };
enum class ModShape { Sine = 0, Triangle, Square, RampUp, RampDown, Random, Sequence, Count };

inline const char* modTargetName(ModTarget t) {
    switch (t) {
        case ModTarget::Pitch: return "Hauteur";
        case ModTarget::Formant: return "Formant";
        case ModTarget::Mix: return "Mix";
        case ModTarget::Choir: return "Foule";
        case ModTarget::Vocoder: return "Vocodeur";
        default: return "Aucune";
    }
}

struct LfoParams {
    bool on = false;
    ModShape shape = ModShape::Sine;
    float rateHz = 2.0f;           // free rate
    bool sync = false;             // follow the host tempo
    int division = 4;              // index in kDivisions (sync)
    float phase = 0.0f;            // 0..1
    float smooth = 0.0f;           // 0..1: rounds the corners (square, ramps, steps)
    float warp = 0.0f;             // -1..1: bends the curve (time spent low / high)
    int steps = 8;                 // 1..16 (sequence)
    std::array<float, 16> seq {};  // -1..1 per step
    ModTarget target = ModTarget::Pitch;
    float depth = 0.0f;            // -1..1 of the target's range
};

struct AmParams {
    bool on = false;
    float attackMs = 10.0f, releaseMs = 120.0f;
    float sensitivity = 0.0f;      // dB added to the level before mapping (-24..+24)
    ModTarget target = ModTarget::Formant;
    float depth = 0.0f;
};

struct PtParams {
    bool on = false;
    float centre = 60.0f;          // MIDI note giving 0
    float range = 12.0f;           // semitones giving +-1
    ModTarget target = ModTarget::Formant;
    float depth = 0.0f;
};

// note values for the sync: 4 bars .. 1/32, with dotted and triplet values
struct Division { const char* name; double beats; };
inline const std::array<Division, 14>& divisions() {
    static const std::array<Division, 14> d { {
        { "4 mesures", 16.0 }, { "2 mesures", 8.0 }, { "1 mesure", 4.0 }, { "1/2", 2.0 }, { "1/4", 1.0 },
        { "1/4 pointée", 1.5 }, { "1/4 triolet", 2.0 / 3.0 }, { "1/8", 0.5 }, { "1/8 pointée", 0.75 },
        { "1/8 triolet", 1.0 / 3.0 }, { "1/16", 0.25 }, { "1/16 pointée", 0.375 }, { "1/16 triolet", 1.0 / 6.0 },
        { "1/32", 0.125 } } };
    return d;
}

// Value of an LFO / sequence at a time position, in -1..1.
//   cycles: position in cycles (free: seconds * rate; synced: beats / division)
inline float lfoValue(const LfoParams& p, double cycles) {
    double ph = cycles + (double) p.phase;
    ph -= std::floor(ph);
    float x = (float) ph;
    // warp: bend the phase so the curve spends more time low (warp < 0) or high (> 0)
    if (std::fabs(p.warp) > 0.001f) {
        const float k = std::exp2(-2.5f * p.warp);
        x = std::pow(x, k);
    }
    const float sm = std::clamp(p.smooth, 0.0f, 1.0f);
    auto softStep = [](float t) { return t * t * (3.0f - 2.0f * t); };
    switch (p.shape) {
        case ModShape::Sine: return std::sin(6.28318530718f * x);
        case ModShape::Triangle: return x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x;
        case ModShape::Square: {
            const float w = 0.5f * sm * 0.5f;   // edge width in cycles (0 = hard)
            if (w < 1.0e-4f) return x < 0.5f ? 1.0f : -1.0f;
            if (x < w) return -1.0f + 2.0f * softStep(0.5f + 0.5f * x / w);
            if (x < 0.5f - w) return 1.0f;
            if (x < 0.5f + w) return 1.0f - 2.0f * softStep((x - (0.5f - w)) / (2.0f * w));
            if (x < 1.0f - w) return -1.0f;
            return -1.0f + 2.0f * softStep(0.5f * (x - (1.0f - w)) / w);
        }
        case ModShape::RampUp: {
            const float v = 2.0f * x - 1.0f;
            if (sm < 1.0e-3f) return v;
            const float e = 0.5f * sm;          // round the reset over the last part of the cycle
            return x > 1.0f - e ? 1.0f - 2.0f * softStep((x - (1.0f - e)) / e) : (2.0f * x / (1.0f - e) - 1.0f);
        }
        case ModShape::RampDown: {
            LfoParams q = p; q.shape = ModShape::RampUp; q.warp = 0; q.phase = 0;
            return -lfoValue(q, (double) x);
        }
        case ModShape::Random: {
            // sample & hold: one random value per cycle, glided by `smooth`
            const double whole = std::floor(cycles + (double) p.phase);
            auto rnd = [](int64_t n) {
                uint32_t s = (uint32_t) (n * 2654435761u) ^ 0x9E3779B9u;
                s ^= s >> 15; s *= 0x2C1B3C6Du; s ^= s >> 12; s *= 0x297A2D39u; s ^= s >> 15;
                return (float) (s & 0xFFFFFF) / 8388607.5f - 1.0f;
            };
            const float a = rnd((int64_t) whole - 1), b = rnd((int64_t) whole);
            if (sm < 1.0e-3f) return b;
            const float t = std::clamp(x / sm, 0.0f, 1.0f);
            return a + (b - a) * softStep(t);
        }
        case ModShape::Sequence: {
            const int n = std::clamp(p.steps, 1, 16);
            const float pos = x * (float) n;
            const int i = std::min(n - 1, (int) pos);
            const float cur = p.seq[(size_t) i], prev = p.seq[(size_t) ((i + n - 1) % n)];
            if (sm < 1.0e-3f) return cur;
            const float t = std::clamp((pos - (float) i) / sm, 0.0f, 1.0f);   // glide into the step
            return prev + (cur - prev) * softStep(t);
        }
        default: return 0.0f;
    }
}

// Envelope follower for AM (level of the voice, attack / release), output 0..1
struct LevelFollower {
    float env = 0.0f, aAtk = 0, aRel = 0;
    void set(float attackMs, float releaseMs, float sr) {
        aAtk = std::exp(-1.0f / (0.001f * std::max(0.1f, attackMs) * sr));
        aRel = std::exp(-1.0f / (0.001f * std::max(1.0f, releaseMs) * sr));
    }
    void reset() { env = 0.0f; }
    inline void push(float x) {
        const float a = std::fabs(x);
        env = a > env ? aAtk * env + (1 - aAtk) * a : aRel * env + (1 - aRel) * a;
    }
    // map the level (-60..0 dBFS, plus the sensitivity) to 0..1
    float value(float sensDb) const {
        const float db = 20.0f * std::log10(std::max(env, 1.0e-6f)) + sensDb;
        return std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
    }
};

} // namespace kossam
