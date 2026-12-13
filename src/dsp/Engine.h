// KoraVox — vocal harmonizer / doubler / pitch-correction engine
#pragma once
#include "Music.h"
#include "Filters.h"
#include "PitchDetector.h"
#include "Psola.h"
#include "Effects.h"
#include "Smoothing.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace koravox {

constexpr int kNumVoices = 6;

struct VoiceParams {
    bool on = false;
    int interval = 2;        // scale steps / chord steps / semitones depending on mode
    float levelDb = -6.0f;
    float pan = 0.0f;        // -1..1
    float formant = 0.0f;    // semitones
    float detuneCents = 0.0f;
    float delayMs = 0.0f;
};

struct EngineParams {
    // Music
    int key = 0;                       // 0 = Do / C
    Scale scale = Scale::Major;
    HarmonyMode mode = HarmonyMode::Scale;
    int chordRoot = 0;
    ChordType chord = ChordType::Major;

    // Lead voice (pitch correction / voice changer), Auto-Tune style controls
    float leadLevelDb = 0.0f;
    bool leadMute = false;
    float correction = 0.0f;           // 0..1 amount of correction
    float retuneMs = 50.0f;            // retune speed: 0 = instant (robot) .. 400 = very gentle
    float tuneHumanize = 0.0f;         // 0..1 slower retune on sustained notes ("Naturel")
    float flexTune = 0.0f;             // 0..1 correct only notes sung close to the target
    float vibrato = 1.0f;              // 0..2 scale of the singer's own vibrato (1 = unchanged)
    float leadPitch = 0.0f;            // semitones (transpose)
    float leadFormant = 0.0f;          // semitones

    // Doubler
    float doubleLevelDb = -60.0f;      // <= -60 = off
    float doubleWidth = 0.8f;          // 0..1
    float doubleTightness = 0.5f;      // 0 loose .. 1 tight
    float doubleDetune = 8.0f;         // cents

    // Harmony global
    float harmonyLevelDb = 0.0f;
    float glideMs = 40.0f;
    float harmonySnap = 0.5f;          // 0 = follow singer's intonation, 1 = perfectly in tune
    float humanize = 0.4f;             // 0..1
    float sibilanceGate = 0.7f;        // 0..1 how much consonants are removed from the harmonies
    std::array<VoiceParams, kNumVoices> voices{};

    // Mixing chain
    float inputDb = 0.0f;
    float hpfHz = 80.0f;
    float lowDb = 0, mudDb = 0, presenceDb = 0, airDb = 0;
    float deEss = 0.0f;
    bool compOn = true;
    float compThreshDb = -18, compRatio = 3, compAttackMs = 8, compReleaseMs = 120, compMakeupDb = 0;
    float echoMix = 0.0f, echoFeedback = 0.3f; int echoDivision = 2; bool echoPingPong = true;
    float reverbMix = 0.0f, reverbSize = 0.5f, reverbDamp = 0.5f, reverbPreMs = 20.0f, reverbWidth = 1.0f;
    bool limiterOn = true;
    float outputDb = 0.0f;
    float mix = 1.0f;                  // global dry/wet
    double bpm = 120.0;

    // Voice smoothing (since 1.4.0)
    float smoothAmount = 0.0f;         // "Lissage": 0..1 depth of the anti-resonance cuts
    float smoothFinesse = 0.5f;        // 0 broad .. 1 surgical
    float leveler = 0.0f;              // "Niveleur": 0..1
    float velvet = 0.0f;               // "Velours": 0..1

    // Section power switches (since 1.4.0): switching one off or on crossfades, never clicks.
    // (The lead, doubler and choir switches are applied by the plug-in through their own levels.)
    bool eqOn = true;                  // EQ + de-esser
    bool smoothOn = true;              // Lissage + Niveleur + Velours
    bool spaceOn = true;               // echo + reverb
};

// Result of the key detection (pitch-class histogram of the sung notes vs. key profiles)
struct KeyEstimate {
    int key = -1;            // 0..11, -1 = not enough singing heard yet
    bool minor = false;
    float confidence = 0;    // 0..1
    float seconds = 0;       // amount of in-tune singing analysed
};

class Engine {
public:
    Engine();
    ~Engine();

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    // in: numIn channels (1 or 2); out: numOut channels (1 or 2). In/out may alias.
    void process(const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                 const EngineParams& p, const int* midiNotes, int numMidiNotes);

    int getLatencySamples() const { return latency + limiter.latency(); }

    // Metering / UI feedback (written on the audio thread)
    std::atomic<float> meterIn{ -100.0f }, meterOut{ -100.0f }, meterGr{ 0.0f }, meterDeEss{ 0.0f };
    std::atomic<float> meterSmooth{ 0.0f }, meterLeveler{ 0.0f }; // largest Lissage cut, Niveleur gain (dB)
    std::array<std::atomic<float>, ResonanceSuppressor::kBands> meterBands {}; // Lissage cut per band (dB), 1 kHz .. 8 kHz
    std::atomic<float> detectedMidi{ 0.0f };
    std::atomic<bool> detectedVoiced{ false };
    std::atomic<float> voiceTargets[kNumVoices];
    std::atomic<float> correctedMidi{ 0.0f };

    // Key detection: start (clears what was heard), read the estimate at any time, stop.
    void startKeyDetection() { keyResetPending.store(true); keyListening.store(true); }
    void stopKeyDetection() { keyListening.store(false); }
    bool isDetectingKey() const { return keyListening.load(); }
    KeyEstimate getKeyEstimate() const;
    static KeyEstimate estimateKey(const float histogram[12]);

    // Shift (in semitones) the given voice should apply for sung pitch `midi`.
    // Exposed for tests. Returns false if the voice should be silent.
    static bool computeHarmonyShift(const EngineParams& p, int voiceIndex, float midi,
                                    int quantisedScaleNote, int quantisedChromatic,
                                    const int* midiNotes, int numMidiNotes, float& shiftOut);

    // Diagnostics for tests: grains that arrived too late to be complete (must stay 0).
    int lateGrains() const;

private:
    void processChunk(int n, const EngineParams& p, const int* midiNotes, int numMidiNotes);
    void controlMark(int64_t k, const PitchMark& m, const EngineParams& p, const int* midiNotes, int numMidiNotes);

    static constexpr int kCtl = kNumVoices + 1; // 0 = lead, 1..6 = harmonies

    double sr = 48000;
    int maxBlock = 512;
    int latency = 0;      // analysis look-ahead + grain reach

    PitchDetector detector;
    InputRing ring;
    MarkTracker marks;
    GrainVoice leadVoice;
    std::array<GrainVoice, kNumVoices> voices;
    std::vector<std::array<GrainControl, kCtl>> ctl; // per mark, ring indexed like the marks

    // scratch buffers
    std::vector<float> monoIn, dryL, dryR, leadOut, voiceOut, busL, busR;

    // delay lines
    DelayLine dryDelayL, dryDelayR, monoDelay;
    std::array<DelayLine, kNumVoices> voiceDelay;

    // per-mark control state
    NoteQuantizer leadQuant, harmQuant, chromQuant;
    int lastLeadNote = -1000;
    float leadSvf1 = 0, leadSvf2 = 0;  // 2.5 Hz low-pass of the sung pitch (vibrato extraction)
    float leadCorr = 0;                // retune-smoothed correction
    float noteAge = 0, unvoicedTime = 1.0f;
    bool hasPitch = false;
    float lastMidi = 0;
    std::array<float, kNumVoices> voiceShiftSmooth{};
    std::array<bool, kNumVoices> voiceShiftInit{};
    std::array<float, kNumVoices> voiceGainCtl{};
    std::array<bool, kNumVoices> voiceWasOn{};
    std::array<int, kNumVoices> voiceTail{};           // samples to keep rendering after switch-off
    std::array<float, kNumVoices> voiceDelaySmooth{};
    std::array<SmoothNoise, kNumVoices> driftPitch, driftTime;
    std::array<SmoothNoise, 2> dblMod;
    std::array<float, 2> dblDelaySmooth{};
    float leadProcMix = 0.0f, leadVoicedMix = 0.0f;
    int64_t outHint = 0;

    // key detection
    std::atomic<bool> keyListening{ false }, keyResetPending{ false };
    std::array<std::atomic<float>, 12> keyHist;

    // gains (smoothed)
    Smoothed gLead, gDouble, gHarm, gIn, gOut, gMix;
    Smoothed gEqWet, gCompWet, gEcho, gRev;   // section crossfades / effect sends

    // chain
    VocalEQ eq;
    DeEsser deEsser;
    Compressor comp;
    Echo echo;
    Reverb reverb;
    Limiter limiter;
    ResonanceSuppressor lissage;
    Leveler leveler;
    Velvet velvet;
    float lastRevSize = -1, lastRevDamp = -1;
    float envIn = 0, envOut = 0;
};

} // namespace koravox
