// KoraVox — monophonic vocal pitch tracker (YIN on a decimated signal)
// Produces time-stamped frames so that pitch-dependent processing can be
// aligned exactly with the (latency-delayed) audio it is applied to.
#pragma once
#include "Filters.h"
#include "Music.h"
#include <vector>
#include <cstdint>

namespace koravox {

struct PitchFrame {
    int64_t centre = 0;   // absolute input sample index of the frame centre
    float f0 = 0;         // Hz (0 if never voiced)
    float midi = 0;       // fractional MIDI note of f0
    float clarity = 0;    // 0..1 (1 = perfectly periodic)
    float rmsDb = -120;   // level of the analysed window
    bool voiced = false;
    bool sibilant = false; // unvoiced + bright + not silent
};

class PitchDetector {
public:
    void prepare(double sampleRate) {
        sr = (float) sampleRate;
        decim = std::max(1, (int) std::lround(sampleRate / 16000.0));
        sa = sr / (float) decim;
        W = (int) std::lround(0.030f * sa);
        tauMin = std::max(2, (int) std::floor(sa / 1400.0f));
        tauMax = (int) std::ceil(sa / 60.0f);
        hop = std::max(16, (int) std::lround(0.004f * sa));
        bufLen = W + tauMax + 2;
        ring.assign((size_t) bufLen * 2, 0.0f);
        lin.assign((size_t) bufLen, 0.0f);
        diff.assign((size_t) tauMax + 2, 0.0f);
        aa1.set(Biquad::LowPass, std::min(1800.0f, 0.45f * sa), 0.5412f, 0, sr);
        aa2.set(Biquad::LowPass, std::min(1800.0f, 0.45f * sa), 1.3066f, 0, sr);
        hpBright.set(Biquad::HighPass, 4000.0f, 0.707f, 0, sr);
        frames.assign(kFrameRing, PitchFrame{});
        reset();
    }

    void reset() {
        aa1.reset(); aa2.reset(); hpBright.reset();
        std::fill(ring.begin(), ring.end(), 0.0f);
        writeIdx = 0; filled = 0; decCount = 0; hopCount = 0;
        inputTime = 0;
        frameCount = 0;
        eFull = eBright = 0;
        lastGood = 0; hist[0] = hist[1] = hist[2] = 0; histN = 0;
        for (auto& f : frames) f = PitchFrame{};
    }

    // Feed n samples of mono input
    void push(const float* x, int n) {
        for (int i = 0; i < n; ++i) {
            float s = x[i];
            float b = hpBright.process(s);
            eFull += s * s;
            eBright += b * b;
            float lp = aa2.process(aa1.process(s));
            ++inputTime;
            if (++decCount >= decim) {
                decCount = 0;
                ring[(size_t) writeIdx] = lp;
                ring[(size_t) (writeIdx + bufLen)] = lp; // mirrored for contiguous reads
                writeIdx = (writeIdx + 1) % bufLen;
                if (filled < bufLen) ++filled;
                if (++hopCount >= hop) {
                    hopCount = 0;
                    if (filled >= bufLen) analyse();
                }
            }
        }
    }

    // Latest frame whose centre is <= t (or the oldest available)
    PitchFrame frameAt(int64_t t) const {
        if (frameCount == 0) return PitchFrame{};
        int64_t n = std::min<int64_t>(frameCount, kFrameRing);
        for (int64_t k = 0; k < n; ++k) {
            const PitchFrame& f = frames[(size_t) ((frameCount - 1 - k) % kFrameRing)];
            if (f.centre <= t) return f;
        }
        return frames[(size_t) ((frameCount - n) % kFrameRing)];
    }

    int64_t time() const { return inputTime; }

    // Upper bound of the delay between a frame's centre and the input time at which that frame
    // exists: frameAt(t) is final (never changes later) once time() >= t + maxLagSamples().
    int maxLagSamples() const { return (int) std::ceil((float) (W + tauMax + 2) * (float) decim * 0.5f) + (hop + 1) * decim; }

private:
    void analyse() {
        // linearise the ring NEWEST FIRST: YIN then always uses the most recent W + tau
        // samples, whatever the pitch, which keeps the frame time-stamp accurate.
        const float* src = &ring[(size_t) writeIdx];
        // the mirrored half guarantees src[0 .. bufLen-1] is valid (oldest -> newest)
        float energy = 0;
        for (int i = 0; i < bufLen; ++i) { float v = src[bufLen - 1 - i]; lin[(size_t) i] = v; energy += v * v; }
        float rms = std::sqrt(energy / (float) bufLen);
        float rmsDb = gainToDb(rms);

        // YIN difference function
        const float* xp = lin.data();
        diff[0] = 0;
        for (int tau = 1; tau <= tauMax; ++tau) {
            float acc = 0;
            const float* a = xp;
            const float* b = xp + tau;
            for (int j = 0; j < W; ++j) { float d = a[j] - b[j]; acc += d * d; }
            diff[(size_t) tau] = acc;
        }
        // cumulative mean normalised difference
        float running = 0;
        diff[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau) {
            running += diff[(size_t) tau];
            diff[(size_t) tau] = running > 0 ? diff[(size_t) tau] * (float) tau / running : 1.0f;
        }
        // absolute threshold
        const float thresh = 0.15f;
        int best = -1;
        for (int tau = tauMin; tau <= tauMax - 1; ++tau) {
            if (diff[(size_t) tau] < thresh) {
                while (tau + 1 <= tauMax - 1 && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau; break;
            }
        }
        if (best < 0) { // fall back to the global minimum
            float m = 1e9f;
            for (int tau = tauMin; tau <= tauMax - 1; ++tau)
                if (diff[(size_t) tau] < m) { m = diff[(size_t) tau]; best = tau; }
        }
        float dmin = diff[(size_t) best];
        // parabolic interpolation
        float t = (float) best;
        if (best > 1 && best < tauMax) {
            float s0 = diff[(size_t) best - 1], s1 = diff[(size_t) best], s2 = diff[(size_t) best + 1];
            float den = s0 + s2 - 2 * s1;
            if (std::fabs(den) > 1e-9f) t += 0.5f * (s0 - s2) / den;
        }
        float f0 = sa / t;
        float clarity = std::clamp(1.0f - dmin, 0.0f, 1.0f);

        float brightRatio = eFull > 1e-12f ? eBright / eFull : 0.0f;
        eFull = eBright = 0;

        bool loudEnough = rmsDb > -50.0f;
        bool voiced = loudEnough && dmin < 0.25f && f0 > 55.0f && f0 < 1500.0f;

        PitchFrame fr;
        // centre of the analysed span, in input samples (decimation filter delay is negligible)
        fr.centre = inputTime - (int64_t) ((float) (W + t) * (float) decim * 0.5f);
        fr.clarity = clarity;
        fr.rmsDb = rmsDb;
        fr.sibilant = !voiced && rmsDb > -55.0f && brightRatio > 0.25f;

        if (voiced) {
            float m = hzToMidi(f0);
            // octave-jump guard: a single frame jumping ~an octave from a stable track is rejected
            if (histN >= 3) {
                float med = median3(hist[0], hist[1], hist[2]);
                float d = m - med;
                if (std::fabs(std::fabs(d) - 12.0f) < 1.0f && !jumpPending) {
                    jumpPending = true; // accept only if it persists for 2 frames
                    m = med;
                } else {
                    jumpPending = false;
                }
            }
            hist[0] = hist[1]; hist[1] = hist[2]; hist[2] = m;
            if (histN < 3) ++histN;
            float mm = histN >= 3 ? median3(hist[0], hist[1], hist[2]) : m;
            fr.voiced = true;
            fr.midi = mm;
            fr.f0 = midiToHz(mm);
            lastGood = fr.f0;
        } else {
            fr.voiced = false;
            fr.f0 = lastGood;
            fr.midi = lastGood > 0 ? hzToMidi(lastGood) : 0.0f;
            if (rmsDb < -50.0f) histN = 0; // new phrase: forget history
        }
        frames[(size_t) (frameCount % kFrameRing)] = fr;
        ++frameCount;
    }

    static float median3(float a, float b, float c) {
        return std::max(std::min(a, b), std::min(std::max(a, b), c));
    }

    static constexpr int64_t kFrameRing = 1024;
    float sr = 48000, sa = 16000;
    int decim = 3, W = 480, tauMin = 11, tauMax = 267, hop = 64, bufLen = 0;
    std::vector<float> ring, lin, diff;
    int writeIdx = 0, filled = 0, decCount = 0, hopCount = 0;
    int64_t inputTime = 0, frameCount = 0;
    Biquad aa1, aa2, hpBright;
    float eFull = 0, eBright = 0;
    float lastGood = 0;
    float hist[3] = {0, 0, 0};
    int histN = 0;
    bool jumpPending = false;
    std::vector<PitchFrame> frames;
};

} // namespace koravox
