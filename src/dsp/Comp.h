// POTAL (Diagnostic Music) — engine 2.0. Stereo.
//
//   MICRO        the recording is first analysed (Engine::learn): what sticks out against a balanced studio
//                voice - harsh or dull highs, boom, thinness - is corrected, whatever the microphone. Then the
//                response of the wanted microphone family (published general character, not a copy of a brand),
//                closeness (proximity) and a touch of tube / transformer colour.
//   LAMPE        optical levelling amplifier: 10 ms attack, two-stage release (half in about 60 ms, the
//                rest over 0.5 to 5 s, longer when the compression has lasted), about 3:1 or limiter,
//                treble emphasis of the detector.
//   TRANSISTOR   FET peak limiter: fixed threshold driven by the input, attack 800 to 20 us, release 1.1 s
//                to 50 ms, 4 / 8 / 12 / 20 and "all buttons"; two revisions (blue: coloured, black: clean).
//   MODERNE      clean feed-forward compressor, times in ms.
//   ADOUCISSEUR  see Deesser.h; then Mix, output, protection under 0 dBFS.
//
// Colour is made only on what lies under 6 kHz, with 2nd and 3rd harmonics: nothing can fold back
// (no aliasing). Detection looks 1.5 ms ahead, so even the fastest attack does not click.
#pragma once
#include "Deesser.h"
#include <array>

namespace comp {

enum Model { Lampe = 0, Transistor, Moderne };

struct Params {
    int model = Transistor;
    bool compOn = true;
    // LAMPE
    float peakRed = 40.0f;      // 0..100
    bool limiter = false;
    float hiFreq = 0.0f;        // 0..1: treble emphasis of the detector
    // TRANSISTOR
    float inputDb = 6.0f;       // -12..36
    int fetRatio = 0;           // 4, 8, 12, 20, all
    float fetAttack = 3.0f, fetRelease = 5.0f;   // 1 (slow) .. 7 (fast)
    bool blue = false;
    // MODERNE
    float amount = 0.45f;       // 0..1
    float ratio = 4.0f;
    float attackMs = 8.0f, releaseMs = 120.0f;
    // common
    bool link = true;           // one detector for both sides
    float calDb = 0.0f;         // level of the voice against the reference (CALER)
    float mix = 1.0f;
    bool autoGain = true;
    float outDb = 0.0f;
    int hum = 0;                // 0 off, 1: 50 Hz, 2: 60 Hz
    // ADOUCISSEUR
    bool softOn = true;
    float soft = 0.4f;
    bool listen = false;
    // MICRO
    bool micOn = false;
    int mic = 0;
    float micAmount = 1.0f;     // 0..1
    float corr[4] = { 0, 0, 0, 0 };   // what the recording microphone needs: body, mud, presence, air (dB)
    float proximity = 0.0f;     // -1 (far) .. 1 (close)
};

struct Curve { float thr, knee, slope; };          // slope = 1 - 1 / ratio
Curve curveOf(const Params& p);
float reductionDb(float levelDb, const Curve& c);  // static, >= 0
float makeupDb(const Params& p);
float fetAttackMs(float knob);
float fetReleaseMs(float knob);

struct Mic { const char* name; const char* hint; float shelfHz, shelfDb, lowHz, lowDb, midHz, midDb, presHz, presDb, presQ, airHz, airDb, colour; };
constexpr int kMics = 9;
extern const Mic mics[kMics];
// from the levels measured by Engine::learn to Params::corr; returns what was wrong with the recording
enum Verdict { Balanced = 0, TooBright, Harsh, Dull, Boomy, Thin, Muddy };
Verdict micCorrection(const float levelDb[5], float corr[4]);
float micCurveDb(const Params& p, float hz, float sr);   // what the microphone stage does at this frequency

class Engine {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset();
    int latencySamples() const { return ahead + soft.latencySamples(); }
    void process(const float* const* in, int numIn, float* const* out, int numOut, int n, const Params& p);

    std::atomic<float> grDb { 0.0f }, inPeak { 0.0f }, outPeak { 0.0f };
    std::atomic<float> inVu { -60.0f }, outVu { -60.0f };   // 300 ms average, 0 VU = -18 dBFS
    std::atomic<float> voiceDb { -100.0f };        // loud parts of the voice, for CALER
    // analysis of the recording microphone: set learn, wait for learnSeconds, read learnDb, clear learn
    std::atomic<bool> learn { false };
    std::atomic<float> learnSeconds { 0.0f };
    std::array<std::atomic<float>, 5> learnDb {};
    dees::Engine soft;

private:
    struct Det { float fast = 0, slow = 0, gr = 0, hist = 0; };
    float fsr = 48000.0f;
    int ahead = 72, pos = 0, mask = 0;
    std::vector<float> dl[2];
    dees::Svf hp[2], emph[2], body[2], micF[2][9], colLp[2][2], dc[2];
    dees::Svf::Coefs hpC, emphC, bodyC, micC[9], colC, dcC;
    Det det[2];
    float gainS = 1, mixS = 1, bodyDb = -1, emphDb = -1, colS = 0, micColS = 0;
    float micKey[9] = { -99, -99, -99, -99, -99, -99, -99, -99, -99 };
    dees::Svf bandF[5][2]; dees::Svf::Coefs bandC[5];
    double bandE[5] = {}; long bandN = 0; float blockE[5] = {}, midTop = -200; int blockN = 0; bool learning = false;
    float micGainS = 1, micGainT = 1, vEnv = 0, vuI = 0, vuO = 0;
    double humPh = 0; float humS = 0; uint32_t rnd = 12345;
    bool fresh = true;
    void setMic(const Params& p);
};

} // namespace comp
