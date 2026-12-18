// Diagnostic Musique Tempo — analysis engine (pure C++, no JUCE).
//
// TEMPO  The music is cut into short frames (about 5 ms apart). In each frame the loudness of 40 bands
//        is compared with the frame before: what rises is an onset (a kick, a snare, a chord). This
//        onset curve repeats with the beat; its autocorrelation shows the period. Each tempo between
//        60 and 200 BPM is scored by the onsets 1, 2, 3... 16 beats later (the far beats give a precision
//        of a few hundredths of BPM), weighted towards the usual tempi; the half and the double are
//        offered too.
// CLE    The notes of the same frames (spectral peaks from 55 Hz to 5 kHz, folded into the 12 notes, the
//        bass counting more) are added up over the whole instrumental, then compared with the 24 major
//        and minor keys.
//
// Real time: the audio thread only copies samples into a lock-free buffer (push); a background thread
// calls work(), which does everything else. A file is analysed with feed() then estimate().
#pragma once
#include <array>
#include <atomic>
#include <complex>
#include <cstdint>
#include <vector>

namespace tempo {

struct Result {
    bool hasTempo = false;
    float bpm = 0.0f;          // the tempo found (60..200 before the user's x2 / ÷2)
    float confidence = 0.0f;   // 0..1
    bool hasKey = false;
    int key = 0;               // 0 = C ... 11 = B
    bool minor = false;
    float keyConfidence = 0.0f;
    float seconds = 0.0f;      // music analysed so far
};

class Analyzer {
public:
    void prepare(double sampleRate);
    void reset();                                  // forget everything (worker thread or before use)

    // audio thread: copy mono samples (lock-free, never blocks; drops samples if the worker is late)
    void push(const float* mono, int n);
    void requestReset() { resetRequested.store(true); }

    // worker thread: analyse what was pushed; every ~second, a new estimate. Returns true on a new result.
    bool work();

    // offline (a file): feed everything, then estimate once
    void feed(const float* mono, int n);
    void estimate();

    Result result() const;
    double frameRate() const { return fr; }

private:
    void analyseFrame();
    void estimateTempo();
    void estimateKey();
    static void fft(std::vector<std::complex<float>>& a, bool inverse);
    void realFft(const float* x, int n, std::vector<std::complex<float>>& out);

    double sr = 48000.0, fr = 187.5;
    int hop = 256, N = 2048;
    // input FIFO (single producer / single consumer)
    std::vector<float> fifo;
    std::atomic<uint32_t> wpos { 0 }, rpos { 0 };
    uint32_t fifoMask = 0;
    std::atomic<bool> resetRequested { false };
    // framing
    std::vector<float> frameBuf, winN, winNc, winBuf;
    std::vector<std::complex<float>> work2;
    int frameFill = 0;
    std::vector<std::complex<float>> spec;
    std::vector<float> mag;
    // onset curve
    std::vector<int> bandOf;           // FFT bin -> band (or -1)
    int numBands = 40;
    std::vector<float> bandE, prevL;
    float refLevel = 1.0e-6f;
    std::vector<float> onset;          // the whole onset curve (capped)
    std::vector<float> meanBuf;
    double meanSum = 0.0;
    int meanPos = 0;
    // chroma
    std::vector<int> binPc;            // FFT bin -> pitch class (or -1)
    std::vector<float> binW, binBass;
    std::array<double, 12> chroma {};
    double chromaTotal = 0.0;
    // timing
    int64_t frames = 0, lastEstimate = 0, voicedFrames = 0;
    // results (written by the worker, read by the UI)
    std::atomic<bool> aHasTempo { false }, aHasKey { false }, aMinor { false };
    std::atomic<float> aBpm { 0.0f }, aConf { 0.0f }, aKeyConf { 0.0f }, aSeconds { 0.0f };
    std::atomic<int> aKey { 0 };
    float lastBpm = 0.0f;
};

} // namespace tempo
