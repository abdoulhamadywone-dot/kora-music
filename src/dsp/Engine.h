// Diagnostic Musique Denoise — processing engine (pure C++, no JUCE).
//
// Signal path (per channel, decisions taken on all channels together):
//   mic -> short pre-delay -> hum notches -> headphone-bleed canceller (needs the side-chain)
//       -> STFT (sqrt-Hann, 75 % overlap)
//            gain per bin = steady-noise / residual-bleed reduction (decision-directed Wiener,
//                           never below a floor set by the amount)
//                         x rumble high-pass (zero phase)
//                         x ambience gate between the phrases (looks 2 frames ahead)
//       -> inverse STFT -> output gain ("listen to what is removed" = input - output)
// Every stage fades in and out; the output never jumps. Latency is constant whatever is on.
#pragma once
#include "Analyzer.h"
#include "BleedCanceller.h"
#include "Fft.h"
#include "HumFilter.h"
#include "NoiseTracker.h"
#include <atomic>
#include <mutex>
#include <vector>

namespace dmd {

struct Params {
    bool  noiseOn = false;   float noiseDb = 12.0f;     // air / hiss / steady background
    bool  humOn = false;     int humMode = 0;           // 0 = auto (analysis, else 50 Hz), 1 = 50 Hz, 2 = 60 Hz
    bool  rumbleOn = false;  float rumbleHz = 70.0f;
    bool  bleedOn = false;   float bleedDb = 12.0f;     // residual instrumental (side-chain)
    bool  gateOn = false;    float gateDb = 18.0f;      // voices / noises around, between phrases
    float gateThresholdOffsetDb = 0.0f;                 // + = gate closes on louder sounds
    bool  listenRemoved = false;
    float outputDb = 0.0f;
};

constexpr int kProfileBands = 64;

// What an analysis learnt and the processing uses; saved with the session.
struct Learned {
    float humHz = 0.0f;                 // 0 = not measured
    float gateThresholdDb = -200.0f;    // -200 = not measured (follows the recording)
    bool  hasProfile = false;
    float profileDb[kProfileBands] = {};// steady noise density per band
};

struct SpectrumView {
    int bins = 0;
    double binHz = 0;
    std::vector<float> input, output, noise;   // dB
};

class Engine {
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double sampleRate, int numChannels);
    void reset();                        // clears the audio buffers; keeps what was learnt
    int latencySamples() const { return latency; }
    void setParams(const Params& p) { params = p; }
    // io: numChannels buffers processed in place; side: side-chain (may be null / 0 channels)
    void process(float* const* io, int numChannels, const float* const* side, int numSide, int n);

    void startAnalysis() { anaRequest.store(1); }
    void stopAnalysis() { anaRequest.store(2); }
    bool isAnalysing() const { return anaRunning.load(); }
    // 1 = start asked, 2 = stop asked, not yet taken by the audio thread (it takes them at the
    // next audio block: hosts may not call the plug-in while the transport is stopped)
    int pendingAnalysisRequest() const { return anaRequest.load(); }
    Report getReport() const;
    bool analysisFinished() { return anaFinished.exchange(false); }   // true once per finished analysis

    Learned getLearned() const;
    void setLearned(const Learned& l);
    void clearLearned();

    bool sidechainActive() const { return scActive.load(); }
    float gateGainDb() const { return gateMeter.load(); }
    bool getSpectrum(SpectrumView& v) const;

    // test hooks
    const float* noiseEstimate() const { return noise.estimate(); }
    int fftSize() const { return N; }
    int hopSize() const { return H; }
    const BleedCanceller& canceller(int c) const { return aec[c]; }
    float bleedResidual() const {                 // bleed left by the canceller / estimated bleed
        double n = 0, d = 0;
        for (size_t k = 0; k < resNum.size(); ++k) { n += resNum[k]; d += resDen[k]; }
        return d > 0 ? (float) (n / d) : 1.0f;
    }
    bool bleedConverged(int c) const { return aec[c].converged(); }

private:
    void processHop();
    void pollControl();
    void applyLearnedToBins();
    void updateRumbleMask();
    void finishAnalysis();

    Params params;
    double sr = 0;
    int nch = 0, H = 256, N = 1024, K = 513, P = 28, preDelay = 256, latency = 0;
    double fps = 172.0;
    float powerScale = 1.0f;   // sum of |X|^2 over bins -> mean square

    RealFft fft;
    std::vector<float> anaWin, synWin;

    struct Chan {
        std::vector<float> pre; int prePos = 0;
        std::vector<float> dry; int dryPos = 0;
        HumFilter hum;
        std::vector<float> mic, err, echo;            // H
        std::vector<float> full, anaBuf;              // H (bleed fully cancelled), N
        std::vector<float> inBuf, echoBuf;            // N (analysis buffers)
        std::vector<cpx> spec[3];                     // last three frames
        std::vector<float> outAcc, outBlk;            // N, H
    };
    Chan ch[kMaxChannels];
    std::vector<float> refBlk, frame, tmp;
    std::vector<cpx> ybuf;
    double refEnergy = 0;
    int pos = 0, cur = 0;
    long long hops = 0;

    BleedReference reference;
    BleedCanceller aec[kMaxChannels];
    NoiseTracker noise, noiseAna;                 // noiseAna: what the diagnostic hears
    Analyzer analyzer;

    std::vector<float> resNum, resDen; float resAvg = 0.01f; bool resLearnt = false;
    std::vector<float> Pa;
    std::vector<float> Pw, Rw, prevClean, zeta, gains[3], rumbleMask, rumbleCur, rawMono;
    float levels[3] = { -150, -150, -150 };
    float wNoise = 0, wBleed = 0, wRumble = 0, wGate = 0, bleedAmt = 0;
    float humDepth = 0, outGain = 1;
    float gateDb = 0; int holdLeft = 0;
    float bgDb = -90, leadDb = -20; bool leadActive = false, aecLead = false, trackInit = false;
    float rumbleHzCur = -1;
    int scHold = 0, nearHold = 0;
    bool sideConnected = false;

    // analysis / learnt (the audio thread owns `learned` and `report`; the UI sees copies)
    Learned learned, learnedShared, pendingLearned;
    Report report, reportShared;
    std::vector<float> profileBins;
    mutable std::mutex sharedLock, specLock;
    bool learnedDirty = false, learnedChanged = false, publishPending = false;
    std::atomic<int> anaRequest { 0 };
    std::atomic<bool> anaRunning { false }, anaFinished { false }, scActive { false };
    std::atomic<float> gateMeter { 0.0f };
    long long anaFrames = 0;
    void publish();

    bool humIdle = true, aecRunning = false;
    float listenMix = 0.0f;
    std::vector<float> specIn, specOut, specNoise;
    int shownBins = 0; double shownBinHz = 0; unsigned specVersion = 0;
};

} // namespace dmd
