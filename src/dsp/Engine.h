// Koddé e Kossam — voice bender engine.
//
//   Hauteur (pitch) and Formant moved separately, +-12 semitones each, without changing the length
//   of the voice (pitch-synchronous grains, one per period of the voice: the formant is the speed at
//   which each grain is read). Flatten locks the whole voice onto one note (robot).
//   Modulators M1, M2 (LFO / 16-step sequence), AM (level of the voice), PT (sung pitch).
//   Vocodeur / talkbox (California Love): a synth played through the mouth of the voice.
//   Foule: the voice becomes a crowd of 2 to 32 singers. Every singer is its own voice: its own
//   vocal tract (formant), its own pitch habits (detune, drift, vibrato), its own timing, colour and
//   place, all following the melody and the phrasing of the singer (or a chord on it).
//   Autotune (off by default): the only part that corrects the notes; off, nothing is corrected
//   and every voice keeps the singer's own intonation. Key: set by hand or detected from the voice.
//
// Every path works at the same output time: the host is told the latency, the voice stays in time.
#pragma once
#include "Psola.h"
#include "Music.h"
#include "Filters.h"
#include "Effects.h"
#include "Modulators.h"
#include "Vocoder.h"
#include <array>
#include <atomic>
#include <vector>

namespace kossam {

using koravox::InputRing;
using koravox::MarkTracker;
using koravox::GrainVoice;
using koravox::GrainControl;
using koravox::PitchDetector;
using koravox::PitchMark;

enum class ChoirChord { Unison = 0, Octaves, Fifth, Major, Minor, Scale, Sus4, Seventh, UnisonMixed, Count };
inline const char* choirChordName(ChoirChord c) {
    switch (c) {
        case ChoirChord::Unison: return "Unisson";
        case ChoirChord::Octaves: return "Octaves";
        case ChoirChord::Fifth: return "Quinte";
        case ChoirChord::Major: return "Majeur";
        case ChoirChord::Minor: return "Mineur";
        case ChoirChord::Scale: return "Selon la gamme";
        case ChoirChord::Sus4: return "Sus4";
        case ChoirChord::Seventh: return "Septième";
        case ChoirChord::UnisonMixed: return "Unisson hommes + femmes";
        default: return "";
    }
}

enum class VocSource { Midi = 0, Voice, Chord, Count };
enum class VocType { Talkbox = 0, Bands, Count };

struct EngineParams {
    // bender
    float pitch = 0.0f;            // semitones -12..12
    float formant = 0.0f;          // semitones -12..12
    bool flatten = false;
    float flattenNote = 50.0f;     // MIDI note (C2 = 36 .. B5 = 83)
    float mix = 1.0f;              // 0..1
    bool voiceOn = true;           // the bent voice itself (off: only vocoder / crowd)
    float voiceDb = 0.0f;
    // modulators
    LfoParams m1, m2;
    AmParams am;
    PtParams pt;
    // key (Selon la gamme, autotune): key -1 = detected from the voice (major / minor)
    int key = -1;
    int scale = 0;                 // koravox::Scale (used when the key is set by hand)
    bool correct = false;          // Autotune: notes put on the key's notes (off: nothing is corrected)
    // vocoder
    bool vocOn = false;
    VocType vocType = VocType::Talkbox;
    VocSource vocSource = VocSource::Voice;
    ChoirChord vocChord = ChoirChord::Major;
    int vocOctave = 0;             // -2..+1
    float vocTimbre = 0.25f;       // 0 saw .. 1 square
    float vocDetune = 8.0f;        // cents
    float vocGlideMs = 40.0f;
    float vocSibilance = 0.6f;     // 0..1 noise on the consonants
    float vocDb = 0.0f;
    // crowd
    bool choirOn = false;
    int choirSingers = 16;         // 2..32 (2-4: doubling)
    ChoirChord choirChord = ChoirChord::Unison;
    float choirWidth = 0.8f;       // 0..1
    float choirHuman = 0.5f;       // 0..1 (pitch, vibrato and timing differences)
    float choirVariety = 0.6f;     // 0..1 (how different the timbres are)
    float choirDistance = 0.35f;   // 0..1 (room)
    float choirDb = 0.0f;
    // output
    float outDb = 0.0f;
    bool limiter = true;
    // host time
    double bpm = 120.0;
    double ppqAtBlock = 0.0;
    bool playing = false;
};

class Engine {
public:
    static constexpr int kTones = 4;            // chord tones of the crowd (grain voices)
    static constexpr int kMaxSingers = 32;

    void prepare(double sampleRate, int maxBlockSize);
    void reset();
    int getLatencySamples() const { return latency + limiter.latency(); }

    // midiNotes: notes held on the MIDI input (vocoder in MIDI mode)
    void process(const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                 const EngineParams& p, const int* midiNotes, int numMidiNotes);

    // for the display
    std::atomic<float> meterIn { -100.0f }, meterOut { -100.0f };
    std::atomic<float> sungMidi { 0.0f }, outMidi { 0.0f };
    std::atomic<float> pitchNow { 0.0f }, formantNow { 0.0f }, mixNow { 1.0f };
    std::atomic<int> vocPlaying { 0 };
    std::atomic<float> choirNotes[4] { { 0.0f }, { 0.0f }, { 0.0f }, { 0.0f } };   // the crowd's notes (midi, 0 = none)
    std::atomic<int> keyInUse { -1 }, scaleInUse { 0 };      // key used now (-1: not known yet)
    std::atomic<bool> keyDetected { false };                 // true: it comes from the voice
    std::atomic<float> modNow[4] { { 0.0f }, { 0.0f }, { 0.0f }, { 0.0f } };   // M1, M2, AM, PT (-1..1)

private:
    void processChunk(int n, const EngineParams& p, const int* midiNotes, int numMidiNotes);
    void controlMark(int64_t k, const PitchMark& m, const EngineParams& p);
    void observeKey(const PitchMark& m);
    bool keyOf(const EngineParams& p, int& key, int& scale) const;
    float modSum(ModTarget target, int64_t t, float markMidi, const EngineParams& p) const;
    double cyclesAt(const LfoParams& l, int64_t t, const EngineParams& p) const;
    float amAt(int64_t t) const;
    void chordIntervals(ChoirChord c, float note, bool keyKnown, int key, int scale, int* iv) const;

    double sr = 48000.0;
    int latency = 0;
    PitchDetector detector;
    MarkTracker marks;
    InputRing ring;
    GrainVoice lead;
    std::vector<std::array<GrainControl, 1 + kMaxSingers>> ctl;
    std::vector<float> monoIn, dryL, dryR, leadOut, toneOut, busL, busR, vocWin;
    koravox::DelayLine dryDelayL, dryDelayR;
    // flatten: glided target so the robot does not click from one note to another
    float flatPrev = 0.0f;
    // autotune
    koravox::NoteQuantizer quant;
    float corr = 0.0f;
    bool corrOn = false;
    // key detection: how long each pitch class was sung (fading over ~25 s)
    std::array<double, 12> pcHist {};
    double pcTotal = 0.0, nextKeyEval = 0.0;
    int keyNow = -1;
    bool keyMinor = false;
    // AM: level per 32 input samples, kept for the time it takes the voice to come out
    LevelFollower amFollow;
    std::vector<float> amRing;
    int amMask = 0;
    // last voiced pitch near the output (PT, vocoder note)
    int64_t outHint = 0;
    float lastVoicedMidi = 0.0f, lastBentMidi = 0.0f;
    // crowd: one voice per singer
    struct Singer {
        float spread = 0, detune = 0, f1 = 0.1f, p1 = 0, f2 = 0.3f, p2 = 0, vibRate = 5.5f, vibPhase = 0, vibDepth = 0;
        float delay = 0, dF = 0.1f, dP = 0, pan = 0, gain = 1, bright = 0;
        int slot = 0;
        bool otherOctave = false;      // "hommes + femmes": sings the octave of the other voices
        bool active = false;
        float lp = 0;                  // colour filter state
    };
    std::array<GrainVoice, kMaxSingers> singerVoice;
    std::array<koravox::DelayLine, kMaxSingers> singerDelay;
    std::array<Singer, kMaxSingers> singer;
    bool mixedUp = true;               // "hommes + femmes": the other voices sing an octave up (low singer)
    koravox::Reverb room;
    koravox::Biquad crowdLp[2];
    float choirMix = 0.0f;
    // vocoder
    CarrierSynth synth;
    Talkbox talkbox;
    BandVocoder bands;
    koravox::Biquad vocHp;
    uint32_t noiseState = 22222u;
    float vocMix = 0.0f, voicedSmooth = 0.0f;
    // levels
    koravox::Smoothed gVoice, gChoir, gVoc, gOut;
    float mixSmooth = 1.0f;
    koravox::Limiter limiter;
    float envIn = 0.0f, envOut = 0.0f;
    int64_t blockStart = 0;
};

} // namespace kossam
