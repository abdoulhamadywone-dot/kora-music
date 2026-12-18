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
//
// Version 1.1 adds, on the same STFT:
//   - sound recognition (SoundClassifier.h) on the input, ahead of the processing: in "Mixage"
//     mode the audio is held back 1.2 s, so a goat, a horn or a knock between two phrases is
//     recognised before it plays and removed from its first instant, even when it is as loud as
//     the singer; sound groups left unticked are kept (only lowered a little);
//   - the background under the voice: its spectrum is learnt between the phrases (radio,
//     traffic, generator, people further away) and taken out of the voice with the same gentle
//     Wiener rule, never deeper than the amount;
//   - the room echo: the late reverberation of the room (after 50 ms) is predicted from the
//     past of the signal with the decay time measured on the take, and lowered.
// Every stage fades in and out; the output never jumps. The latency only depends on the mode.
#pragma once
#include "Analyzer.h"
#include "BleedCanceller.h"
#include "Fft.h"
#include "HumFilter.h"
#include "NoiseTracker.h"
#include "SoundClassifier.h"
#include <atomic>
#include <cmath>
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
    bool  ambOn = false;     float ambDb = 10.0f;       // background under the voice
    bool  reverbOn = false;  float reverbDb = 6.0f;     // room echo
    unsigned int removeMask = defaultRemoveMask();      // sound groups to remove (bit = kCategories index)
    int   lookMode = 0;                                 // 0 = Mixage (look-ahead), 1 = Direct (low latency)
    bool  offline = false;                              // non-realtime render: wait for the recogniser
    bool  listenRemoved = false;
    float outputDb = 0.0f;
};

constexpr double kLookAheadSeconds = 1.2;

// What the recogniser heard since the list was cleared (also restored with the project).
struct SceneReport {
    bool  model = false;                       // the recogniser is loaded
    float seconds = 0;                         // audio heard
    int   count[kNumCategories] = {};          // 0.12 s steps (kPatchHopSeconds) where the group was heard
    float best[kNumCategories] = {};           // best score
    float lastSeconds[kNumCategories] = {};    // when it was last heard (s from the start of the list)
    float live[kNumCategories] = {};           // now (at the output): score / threshold
    bool  heard(int c) const { return count[c] > 0; }
};

constexpr int kProfileBands = 64;

// What an analysis learnt and the processing uses; saved with the session.
struct Learned {
    float humHz = 0.0f;                 // 0 = not measured
    float gateThresholdDb = -200.0f;    // -200 = not measured (follows the recording)
    float rt60 = 0.0f;                  // room decay time (s), 0 = not measured
    float reverbShare = 0.0f;           // share of the echo in a held note (0..1), 0 = not measured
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
    int latencyFor(int mode) const { return lookFor(mode) + preDelay + N + 2 * H; }
    // the recogniser's weights (shared by all instances); before prepare
    void setModel(std::shared_ptr<const YamnetModel> m) { scene.setModel(std::move(m)); }
    SceneReport getScene() const;
    void clearScene() { sceneClear.store(true); }
    void restoreScene(const SceneReport& s);
    float roomDecaySeconds() const { return rt60Live.load(); }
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
    int lookFor(int mode) const { return mode == 0 ? (int) std::ceil(kLookAheadSeconds * sr / H) * H : 0; }
    void configureLook(int mode);
    void sceneAt(long long pos, float& intrude, float& softIntrude, float& keep);
    void trackDecay(float L, float T);
    void publishScene();
    void processHop();
    void pollControl();
    void applyLearnedToBins();
    void updateRumbleMask();
    void finishAnalysis();

    Params params;
    double sr = 0;
    int nch = 0, H = 256, N = 1024, K = 513, P = 28, preDelay = 256, latency = 0;
    int sceneStride = 1;                        // patches skipped by the recogniser (Direct: 4)
    float voicePres = 0.0f;                     // 0..1: the singer is singing in the current frame
    static constexpr float kVoiceKeepNoise = 0.6f, kVoiceKeepEcho = 0.5f;   // share of the reduction spared in the phrases
    int lookMode = 0, look = 0, preLen = 256, maxPre = 256, maxLatency = 0;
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

    // look-ahead: the side-chain and the diagnostic's raw input are held back like the voice
    std::vector<float> scDelay, anaDelay; int scDelayPos = 0, anaDelayPos = 0;
    std::vector<float> anaMono;
    // sound recognition
    SoundScene scene;
    long long inCount = 0;                       // input samples since reset (the recogniser's clock)
    static constexpr int kPatchHist = 64;
    PatchResult patches[kPatchHist]; int patchCount = 0, patchNext = 0;
    int sceneRun[kNumCategories] = {};      // heard in the last 3 patches (bits, newest = 1)
    SceneReport sceneAcc, sceneShared, scenePending;
    mutable std::mutex sceneLock;
    std::atomic<bool> sceneClear { false };
    bool sceneRestore = false;
    long long sceneSamples = 0;
    float sceneT = -60.0f;                       // the boundary handed to the recogniser

    // background under the voice
    std::vector<float> amb; bool ambLearnt = false; int sinceLead = 0; float wAmb = 0;
    // room echo
    std::vector<float> revSmooth, revStore, revRing, revEst, Itot; int revR = 9, revPos = 0; float wRev = 0;
    std::vector<float> decayL; int decayPos = -1; float decayStart = 0;
    float rt60s[32] = {}, shares[32] = {}; int rt60n = 0, rt60next = 0;
    std::atomic<float> rt60Live { 0.0f }, shareLive { 0.0f };
    float levelHist[512] = {}; int levelPos = 0;     // frame levels, ~1.5 s at 48 kHz
    bool prevLead = false;

    bool humIdle = true, aecRunning = false;
    float listenMix = 0.0f;
    std::vector<float> specIn, specOut, specNoise;
    int shownBins = 0; double shownBinHz = 0; unsigned specVersion = 0;
};

} // namespace dmd
