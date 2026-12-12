// KoraVox — vocal harmonizer / doubler / pitch-correction engine
#pragma once
#include "Music.h"
#include "Filters.h"
#include "PitchDetector.h"
#include "Effects.h"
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

    // Lead voice (pitch correction / voice changer)
    float leadLevelDb = 0.0f;
    bool leadMute = false;
    float correction = 0.0f;           // 0..1
    float retuneMs = 50.0f;
    float leadPitch = 0.0f;            // semitones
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
    float sibilanceGate = 0.7f;        // 0..1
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
};

// Lightweight wrapper so the stretcher implementation stays out of the header
class VoiceShifter;

class Engine {
public:
    Engine();
    ~Engine();

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    // in: numIn channels (1 or 2); out: numOut channels (1 or 2). In/out may alias.
    void process(const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                 const EngineParams& p, const int* midiNotes, int numMidiNotes);

    // The stretcher delays by (input + output latency - 1); the dry path is matched to that.
    int getLatencySamples() const { return latency - 1 + limiter.latency(); }

    // Metering / UI feedback (written on the audio thread)
    std::atomic<float> meterIn{ -100.0f }, meterOut{ -100.0f }, meterGr{ 0.0f }, meterDeEss{ 0.0f };
    std::atomic<float> detectedMidi{ 0.0f };
    std::atomic<bool> detectedVoiced{ false };
    std::atomic<float> voiceTargets[kNumVoices];
    std::atomic<float> correctedMidi{ 0.0f };

    // Shift (in semitones) the given voice should apply for sung pitch `midi`.
    // Exposed for tests. Returns false if the voice should be silent.
    static bool computeHarmonyShift(const EngineParams& p, int voiceIndex, float midi,
                                    int quantisedScaleNote, int quantisedChromatic,
                                    const int* midiNotes, int numMidiNotes, float& shiftOut);

private:
    void processChunk(int offset, int n, const EngineParams& p, const int* midiNotes, int numMidiNotes);

    double sr = 48000;
    int maxBlock = 512;
    int latency = 0;      // stretcher latency (input + output)
    int inLat = 0;
    int64_t time = 0;     // absolute input sample index

    PitchDetector detector;
    std::unique_ptr<VoiceShifter> lead;
    std::array<std::unique_ptr<VoiceShifter>, kNumVoices> voices;

    // scratch buffers
    std::vector<float> monoIn, dryL, dryR, leadOut, voiceOut, busL, busR, tmp;

    // delay lines
    DelayLine dryDelayL, dryDelayR, monoDelay;
    std::array<DelayLine, kNumVoices> voiceDelay;

    // state
    NoteQuantizer leadQuant, harmQuant, chromQuant;
    float leadCorrSmooth = 0;
    std::array<float, kNumVoices> voiceShiftSmooth{};
    std::array<bool, kNumVoices> voiceShiftInit{};
    std::array<float, kNumVoices> voiceGain{};      // active/mute ramp
    std::array<float, kNumVoices> voiceDelaySmooth{};
    std::array<bool, kNumVoices> voiceWasOn{};
    std::array<SmoothNoise, kNumVoices> driftPitch, driftTime;
    std::array<SmoothNoise, 2> dblMod;
    std::array<float, 2> dblDelaySmooth{};
    float gateGain = 1.0f;
    float leadProcMix = 0.0f;
    bool hasPitch = false;
    float lastF0 = 0;

    // gains (smoothed)
    Smoothed gLead, gDouble, gHarm, gIn, gOut, gMix;

    // chain
    VocalEQ eq;
    DeEsser deEsser;
    Compressor comp;
    Echo echo;
    Reverb reverb;
    Limiter limiter;
    float lastRevSize = -1, lastRevDamp = -1;
    float envIn = 0, envOut = 0, grHold = 0;
};

} // namespace koravox
