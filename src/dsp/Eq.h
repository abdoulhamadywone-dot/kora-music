// LAABAL — the equaliser engine (pure C++, no framework).
//
// 8 bands. Each band is an analog-matched filter: poles by impulse invariance and zeros chosen so the
// digital magnitude equals the analog prototype's at DC, at the band frequency and at Nyquist
// (M. Vicanek, "Matched Second Order Digital Filters", 2016). So a bell at 12 kHz keeps its width
// and a high shelf keeps rising up to 20 kHz, with no "cramping" near Nyquist, at zero latency and
// without oversampling.
// Every change is smoothed (frequency, gain and width glide; a change of type, slope or placement
// crossfades), so nothing clicks, even while a band is moved during playback or automation.
#pragma once
#include <atomic>
#include <cstddef>
#include <vector>

namespace deq {

constexpr int kBands = 8;
constexpr int kMaxSections = 4;     // 48 dB/oct = 4 second-order sections

enum Type { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, kNumTypes };
enum Place { Stereo = 0, Mid, Side, Left, Right, kNumPlaces };
// slopes of the cuts: 6, 12, 18, 24, 36, 48 dB/oct
constexpr int kNumSlopes = 6;
int slopeOrder(int slope);          // filter order (1..8)

struct BandParams {
    bool on = false;
    int type = Bell;
    float freq = 1000.0f;           // Hz
    float gain = 0.0f;              // dB (bells and shelves)
    float q = 1.0f;
    int slope = 3;                  // cuts only
    int place = Stereo;
    float dynRange = 0.0f;          // dB: < 0 the band dips when the signal there passes the threshold,
                                    // > 0 it lifts; 0 = static band
    float dynThreshold = -24.0f;    // dBFS of the signal in the band
};

struct Params {
    BandParams band[kBands];
    float outputDb = 0.0f;
    bool autoGain = false;          // keeps the loudness when boosting or cutting
    int solo = -1;                  // listen to the region of one band (-1: off)
};

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double magnitude2(double w) const;      // |H(e^jw)|^2
};

// The filter sections of a band (static gain + dynamic offset). Returns the number of sections.
int designBand(const BandParams& b, double fs, double gainDb, Biquad out[kMaxSections]);
// The analog prototype's magnitude in dB at hz (for tests and for the drawn curve's reference)
double analogBandDb(const BandParams& b, double hz, double gainDb);
// Magnitude in dB of a designed band at hz
double bandDb(const Biquad* s, int n, double fs, double hz);
// The level change the auto gain applies for this set of bands (dB)
float autoGainFor(const Params& p, double fs);
// Does the band move with the signal?
inline bool isDynamic(const BandParams& b) { return b.on && (b.dynRange > 0.001f || b.dynRange < -0.001f) && (b.type == Bell || b.type == LowShelf || b.type == HighShelf); }

class Equalizer {
public:
    Equalizer() : scopePre((std::size_t) kScope, 0.0f), scopePost((std::size_t) kScope, 0.0f) {}   // usable before prepare()
    void prepare(double sampleRate, int maxBlock);
    void reset();
    void setParams(const Params& p) { target = p; }
    void process(float* const* io, int numChannels, int numSamples);

    // read by the editor (any thread)
    float dynamicOffsetDb(int b) const { return dynOffset[b].load(std::memory_order_relaxed); }
    float appliedAutoGainDb() const { return autoGainDb.load(std::memory_order_relaxed); }
    float outputPeak() { return peakOut.exchange(0.0f); }
    double sampleRate() const { return fs; }
    // the last n samples (mono) before and after the EQ, for the analyser; n <= kScope
    static constexpr int kScope = 8192;
    void copyScope(float* pre, float* post, int n) const;

private:
    struct Band {
        // smoothed values actually applied
        double freqLog = 0, gain = 0, qLog = 0;
        int type = Bell, slope = 3, place = Stereo;
        bool on = false;
        double mix = 0;             // 0..1 crossfade of the band in/out
        int nSec = 0;
        Biquad sec[kMaxSections];
        double z[2][kMaxSections][2] = {};
        // dynamics
        Biquad detector;
        double dz[2] = { 0, 0 };
        double env = 0, offsetDb = 0, designedOffset = 1e9;
        double atk = 0.01, rel = 0.001;     // envelope speeds (slower for low bands: no ripple)
        bool dirty = true;
    };
    void updateBand(int i, int blockLen);
    void designNow(int i);

    double fs = 48000.0;
    Params target;
    Band band[kBands];
    double outGain = 1.0, soloMix = 0.0;
    int soloBand = -1;
    Biquad soloFilter;
    double soloZ[2][2] = {};
    float lastAuto = 0.0f;
    Params lastAutoParams;
    bool autoKnown = false;

    std::vector<float> scopePre, scopePost;
    std::atomic<int> scopePos { 0 };
    std::atomic<float> dynOffset[kBands] {};
    std::atomic<float> autoGainDb { 0.0f };
    std::atomic<float> peakOut { 0.0f };
};

} // namespace deq
