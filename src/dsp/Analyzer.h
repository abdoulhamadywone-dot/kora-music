// Diagnostic Musique Denoise — the "diagnostic": listens to the recording while it plays and
// says what is in it besides the lead vocal.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace dmd {

struct Report {
    bool  valid = false;           // enough material analysed (a few seconds with singing)
    float seconds = 0;             // audio analysed
    float leadDb = -120;           // typical level of the lead vocal (dBFS, RMS)
    float backgroundDb = -120;     // typical level between the phrases

    bool  noiseFound = false;      // air / hiss / steady background
    float noiseDb = -120;          // level of the steady background

    bool  humFound = false;        // mains hum
    float humHz = 0, humDb = -120, humAboveDb = 0;

    bool  rumbleFound = false;     // very low rumble (< 60 Hz)
    float rumbleDb = -120;
    float rumbleAboveDb = 0;       // below 60 Hz compared with 60 - 250 Hz

    bool  sidechain = false;       // the instrumental is connected to the side-chain input
    bool  bleedFound = false;      // instrumental leaking from the headphones
    float bleedDb = -120;          // level of that leak
    float bleedCancelDb = 0;       // how much the canceller already removes (with side-chain)
    float activeFlatnessDb = 0;    // spectral flatness of the moving parts of the silences (breaths ~ -5, voiced talk < -9)
    float bleedMatch = 0;          // share of the canceller's estimate really found in the mic (1 = all, <= 0 = none)
    bool  musicInGaps = false;     // without side-chain: music-like sound between the phrases

    bool  ambienceFound = false;   // voices / noises around, between the phrases
    float ambienceDb = -120;
    float ambiencePercent = 0;     // share of the silences where something is heard

    float gateThresholdDb = -200;  // lead / background boundary found (-200 = unknown)

    bool  reverbFound = false;     // the room echoes enough to be worth lowering
    float rt60 = 0;                // room decay time measured on the phrase ends (s), 0 = unknown
    bool  ambUnderFound = false;   // a background loud enough to be heard under the voice
    float ambUnderDb = 0;          // lead level minus the background between the phrases (dB)

    // raw measurements behind the decisions (silences only)
    float gapActivePercent = 0;    // frames more than 6 dB above the quietest silences
    float hfFlux = 0, midFlux = 0; // average level change over ~25 ms, > 5 kHz / 300 Hz-3 kHz (dB)
    float flatnessDb = 0;          // average spectral flatness 200 Hz - 5 kHz
};

// Per-frame measurements handed over by the engine.
struct FrameInfo {
    float levelDb = -150;          // 120 Hz - 8 kHz, after bleed cancellation, before reduction
    float noiseBandDb = -150;      // steady background over the same band
    float noiseFullDb = -150;      // steady background, whole spectrum above 60 Hz
    float lowDb = -150;            // below 60 Hz
    float lowMidDb = -150;         // 60 - 250 Hz
    float flatnessDb = 0;          // spectral flatness 200 Hz - 5 kHz (0 dB = flat, music << 0)
    float hfDb = -150, midDb = -150;// 5-12 kHz and 300 Hz-3 kHz levels
    bool  sidechain = false;
    bool  noiseValid = true;       // the steady background estimate has settled
    double micE = 0, errE = 0, echoE = 0;   // bleed canceller energies for this hop
    int   samples = 0;             // hop length * channels (to turn energies into levels)
};

struct DbHist {
    static constexpr int kBins = 340;
    static constexpr float kLo = -160.0f, kStep = 0.5f;
    uint32_t h[kBins] = {};
    uint32_t n = 0;
    void clear();
    void add(float db);
    float quantile(float q) const;                         // -160 if empty
    float quantileBetween(float q, float lo, float hi) const;
    uint32_t countBetween(float lo, float hi) const;
    float otsu(float lo) const;                            // two-class split above lo
};

class Analyzer {
public:
    void prepare(double sampleRate, int hop, double maxSeconds = 182.0);
    void begin();
    void raw(const float* mono, int n);                    // input before any processing
    void frame(const FrameInfo& f);
    void compute(Report& r) const;                         // provisional or final report
    bool full() const { return nrec >= recs.size(); }

private:
    double sr = 48000;
    int hop = 256;
    // Every frame is kept (compactly) so that lead / silence can be decided afterwards with
    // the boundary found on the whole take, and with margins around the phrases.
    struct Rec {
        float level, noiseBand, low, lowMid, hf, mid, flat;
        float micE, errE, echoE;
        int   samples;
        bool  sc, noiseValid;
    };
    std::vector<Rec> recs;
    size_t nrec = 0;
    mutable std::vector<uint8_t> gap;
    long long frames = 0, scFrames = 0;
    DbHist level, noiseFull;

    // hum probes: 2 families (50 / 60 Hz) x 6 harmonics x (centre, -8 Hz, +8 Hz)
    static constexpr int kFam = 2, kHarm = 6, kProbes = kFam * kHarm * 3, kMaxBlocks = 720;
    double coeff[kProbes] = {}, s1[kProbes] = {}, s2[kProbes] = {};
    int blockLen = 0, blockPos = 0, blockCount = 0;
    double winSum = 0, wc = 1, ws = 0, wcos = 1, wsin = 0;   // rotating phasor for the Hann weight
    std::vector<float> ratio, hlevel;                       // per block
    std::vector<int> blockEnd;                              // frames seen when each block ended
    void endBlock();
};

} // namespace dmd
