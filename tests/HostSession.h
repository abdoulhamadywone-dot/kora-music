// Diagnostic Musique Denoise — a synthetic recording session for the plug-in tests.
#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <random>
#include <vector>

// A recording session: sung phrases (1.6 s on, 0.8 s off), hiss, and the instrumental leaking
// from the headphones (the instrumental itself goes to the side-chain).
struct Session {
    double sr;
    std::mt19937 rng { 5 };
    std::normal_distribution<float> nd { 0.0f, 1.0f };
    double vPhase = 0, t = 0;
    std::vector<float> scHist = std::vector<float>(256, 0.0f);
    int scPos = 0;
    explicit Session(double rate) : sr(rate) {}
    bool singing() const { return std::fmod(t, 2.4) < 1.6; }
    void next(float& mic, float& sc) {
        const double pi2 = 2.0 * juce::MathConstants<double>::pi;
        // instrumental: bass note, chord, hi-hat noise bursts every 1/8 at 120 bpm
        const double beat = std::fmod(t, 0.25);
        const float hat = (float) (0.08 * std::exp(-beat * 60.0) * nd(rng));
        sc = (float) (0.15 * std::sin(pi2 * 55.0 * t) + 0.05 * std::sin(pi2 * 330.0 * t) + 0.04 * std::sin(pi2 * 392.0 * t)) + hat;
        scHist[(size_t) scPos] = sc;
        const float leak = 0.03f * scHist[(size_t) ((scPos + 256 - 90) % 256)];   // -30 dB, ~2 ms late
        scPos = (scPos + 1) % 256;
        float voice = 0.0f;
        if (singing()) {
            const double ph = std::fmod(t, 2.4);
            const double env = std::min(1.0, ph / 0.03) * std::min(1.0, (1.6 - ph) / 0.05);
            const double f = 220.0 * std::pow(2.0, 0.3 / 12.0 * std::sin(pi2 * 5.5 * t));
            vPhase += pi2 * f / sr;
            voice = (float) (env * (0.2 * std::sin(vPhase) + 0.08 * std::sin(2 * vPhase) + 0.04 * std::sin(3 * vPhase)));
        }
        mic = voice + leak + 0.001f * nd(rng);   // hiss at -60 dBFS
        t += 1.0 / sr;
    }
};
