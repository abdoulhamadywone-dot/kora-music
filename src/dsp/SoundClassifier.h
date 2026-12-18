// Diagnostic Musique Denoise — recognises the sounds around the singer (animals, vehicles,
// voices, music, knocks...), entirely on the computer: no internet, works in offline renders.
//
// The recogniser is YAMNet (Google, Apache 2.0): a MobileNet v1 trained on AudioSet that scores
// 521 sound classes on 0.96 s of audio. Its weights ship inside the plug-in (8-bit, 3.8 MB) and
// run here in plain C++.
//
//   input (any rate) -> mono -> 16 kHz (windowed sinc) -> log-mel 64 bands, 10 ms frames
//                    -> patches of 96 frames every 12 frames (0.96 s every 0.12 s: the fine
//                       step lets the engine follow where a noise starts and stops, and check
//                       that the patches centred on a frame hear no voice before removing it)
//                    -> network (worker thread) -> scores per sound group (SoundCategories.h)
//
// The audio thread only resamples and computes the spectrum (cheap); the network runs on a
// worker thread. In an offline render the audio thread waits for each result, so the output
// does not depend on the speed of the computer.
#pragma once
#include "Fft.h"
#include "SoundCategories.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace dmd {

constexpr int kYamnetClasses = 521;
constexpr int kPatchFrames = 96, kPatchHop = 12, kMelBands = 64;
constexpr double kPatchHopSeconds = kPatchHop * 0.01;

struct YamnetModel {
    struct Separable { int C = 0, F = 0, stride = 1; std::vector<float> dw, dwb, pw, pwb; };
    std::vector<float> w1, b1;            // first conv: [32][9], [32]
    std::vector<Separable> layers;        // dw: [9][C] (tap-major), pw: [C][F]
    std::vector<float> wl, bl;            // logits: [1024][521], [521]
};

// nullptr if the data is not a valid packed model (tools/pack_yamnet.py)
std::shared_ptr<const YamnetModel> loadYamnetModel(const void* data, size_t size);
std::shared_ptr<const YamnetModel> loadYamnetModelFile(const char* path);

// One inference (0.96 s patch, [96][64] log-mel) -> 521 scores (sigmoid). Not thread-safe per
// scratch; one scratch per thread.
class YamnetRunner {
public:
    explicit YamnetRunner(std::shared_ptr<const YamnetModel> m);
    void run(const float* patch, float* scores);
    const float* embedding() const { return emb.data(); }
private:
    std::shared_ptr<const YamnetModel> model;
    std::vector<float> a, b, emb;
};

// The 16 kHz log-mel front end (exactly YAMNet's: 25 ms periodic Hann, 512-point FFT,
// magnitude, 64 HTK mel bands 125-7500 Hz, log(x + 0.001)).
class LogMelFrontEnd {
public:
    void prepare(double inputRate);
    void reset();
    // returns the number of new 10 ms frames; frames are read with frame(i) (i < that count)
    int push(const float* mono, int n);
    const float* frame(int i) const { return &out[(size_t) i * kMelBands]; }
    float frameLevelDb(int i) const { return outLevel[(size_t) i]; }   // 125-7500 Hz, dBFS
    double inputRate() const { return rate; }
private:
    void resampleAvailable();
    void analyseAvailable();
    double rate = 0, step = 1.0;          // input samples per 16 kHz sample
    int halfWidth = 0, tableRes = 512;
    std::vector<float> table;             // windowed sinc, |x| in input samples * tableRes
    std::vector<float> in; long long inBase = 0;     // input history (absolute index of in[0])
    double nextT = 0;                     // input-time of the next 16 kHz sample
    std::vector<float> s16; int s16Count = 0;         // 16 kHz samples not yet framed
    RealFft fft;
    std::vector<float> win, frameBuf, mel;            // mel: [257][64] dense (mostly zero)
    std::vector<int> melLo, melHi;
    std::vector<cpx> spec;
    std::vector<float> out, outLevel;
};

struct PatchResult {
    long long startSample = 0;   // input samples (at the rate given to prepare), from reset()
    long long endSample = 0;
    float category[kNumCategories] = {};
    float voice = 0;             // singer (speech / singing) score
    float gapFraction = 0;       // share of the patch quieter than the singer boundary
    int topClass = -1; float topScore = 0;
};

class SoundScene {
public:
    SoundScene();
    ~SoundScene();
    void setModel(std::shared_ptr<const YamnetModel> m);   // before prepare (message thread)
    bool hasModel() const { return model != nullptr; }
    void prepare(double inputRate);                          // starts the worker thread
    void reset();                                            // audio thread (or while stopped)
    // audio thread: mono input; boundaryDb = level under which the singer is silent (dBFS)
    void push(const float* mono, int n, float boundaryDb, bool offline);
    void setHopFrames(int frames) { hopFrames = std::max(1, frames); }   // audio thread
    bool pop(PatchResult& r);                                // audio thread
    int dropped() const { return droppedPatches; }

    static void categoryScores(const float* scores, float* cat, float& voice);

private:
    void workerLoop();
    void stopWorker();
    struct Slot { std::vector<float> patch; long long start = 0, end = 0; float gap = 0; unsigned gen = 0; };
    struct Result { PatchResult r; unsigned gen = 0; };
    static constexpr int kSlots = 32, kResults = 64;

    std::shared_ptr<const YamnetModel> model;
    std::unique_ptr<YamnetRunner> runner;
    LogMelFrontEnd fe;
    std::vector<float> hist;  int histFrames = 0;     // last 96 frames, [96][64] ring by row
    std::vector<unsigned char> histGap;
    long long framesTotal = 0;
    int sinceLastPatch = 0;
    int hopFrames = kPatchHop;
    Slot slots[kSlots];
    std::atomic<int> slotWrite { 0 }, slotRead { 0 };
    Result results[kResults];
    std::atomic<int> resWrite { 0 }, resRead { 0 };
    std::vector<float> scores;
    std::thread worker;
    std::atomic<bool> running { false };
    std::atomic<unsigned> generation { 0 };
    int droppedPatches = 0;
};

} // namespace dmd
