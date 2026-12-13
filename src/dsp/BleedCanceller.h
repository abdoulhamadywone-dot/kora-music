// Diagnostic Musique Denoise — headphone bleed canceller.
//
// The instrumental that leaks from the headphones into the microphone is a filtered copy of
// the instrumental itself. When the instrumental is sent to the plug-in's side-chain input,
// an adaptive filter learns that leak path (headphone -> air -> mic) and subtracts its
// estimate from the vocal. Because the estimate is *subtracted* (not a spectral gate), the
// voice underneath is left untouched.
//
// Algorithm: multi-delay block frequency-domain adaptive filter (overlap-save, block B,
// FFT 2B, P partitions), two filters (a background filter that adapts and a foreground
// filter used for the output, copied from the background only when it is measurably
// better). It learns only in the silences of the voice (the singer's attacks are also caught
// inside the block by a jump of the error), with a learning rate per bin scaled by the
// coherence between the instrumental and the mic: full speed where the bleed dominates,
// nearly still where the mic only holds air or hum (otherwise the filter would chase that
// noise and add some of it back), plus a slight leak there so nothing learnt by chance stays.
#pragma once
#include "Fft.h"
#include <cstddef>
#include <vector>

namespace dmd {

// Spectra of the last P blocks of the reference (the side-chain instrumental), shared by
// the cancellers of every vocal channel.
class BleedReference {
public:
    void prepare(int blockSize, int partitions);
    void clear();
    void push(const float* x);                    // blockSize new samples
    const cpx* spectrum(int age) const {          // age 0 = newest block
        return spec.data() + (size_t) (((head - age + P) % P) * K);
    }
    const float* power() const { return pow.data(); }
    const float* tapPower() const { return sum.data(); }   // sum of |X|^2 over the P blocks
    float regulariser() const { return reg; }
    double lastEnergy() const { return energy; }  // sum of squares of the newest block
    int blockSize() const { return B; }
    int partitions() const { return P; }

private:
    int B = 0, P = 0, K = 0, head = 0;
    RealFft fft;
    std::vector<float> frame;    // 2B: previous block + new block
    std::vector<cpx> spec;       // P * K
    std::vector<float> pow, raw; // smoothed |X|^2 per bin (bias-corrected / raw average)
    std::vector<float> sum;      // sum of |X|^2 over the P blocks in the history
    int sinceRefresh = 0;
    double fill = 0.0;
    long long pushes = 0;
    float reg = 1.0e-12f;
    double energy = 0;
};

class BleedCanceller {
public:
    void prepare(int blockSize, int partitions, double sampleRate);
    void resetFilter();
    // mic -> err (mic minus the estimated bleed) and echo (the estimated bleed).
    // nearEnd: the singer is (or was just) singing; the filter then does not learn.
    void process(const BleedReference& ref, const float* mic, float* err, float* echo, bool nearEnd);

    bool converged() const { return adapted; }
    bool learning() const { return learnt; }      // the filter learnt in the last block
    // energies of the last block (sum of squares)
    double micEnergy = 0, errEnergy = 0, echoEnergy = 0;
    long long statLearn = 0, statTalk = 0, statNear = 0, statFg = 0, statBgReset = 0, statReset = 0;   // blocks (diagnostics)

private:
    int B = 0, P = 0, K = 0, M = 0;
    long long blocks = 0;
    RealFft fft;
    std::vector<cpx> Wf, Wb;                      // foreground / background filters, P * K
    std::vector<cpx> acc, Eb, Dk;
    // per-bin coherence between the mic and the estimated bleed, measured in the silences: how
    // much of each bin is really bleed (it scales the learning rate per bin)
    long long cohCount = 0; double cohAvg = 0.02;
    std::vector<cpx> Yk, cohDY;
    std::vector<float> cohYY, cohDD, coh;
    std::vector<float> tmp, yf, yb, ef, eb, eo, fade, mu;
    double Davg1 = 0, Davg2 = 0, Dvar1 = 0, Dvar2 = 0;
    double sumAdapt = 0;
    bool adapted = false, learnt = false;
    // double talk: error / estimated bleed ratio (dB), its usual value, and a hold
    double rhoMean = 0; bool rhoInit = false; int talkHold = 0, holdBlocks = 17, suspect = 0;
    double rhoAvg = 0.02, sampleRateHz = 48000;

    void filterOutput(const BleedReference& ref, const std::vector<cpx>& W, float* y);
    void spectrumOfBlock(const float* x, cpx* out);   // FFT of [0 .. 0, x]
};

} // namespace dmd
