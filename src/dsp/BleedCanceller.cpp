// Diagnostic Musique Denoise — headphone bleed canceller (see BleedCanceller.h)
#include "BleedCanceller.h"
#include <algorithm>
#include <cmath>

namespace dmd {

static constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------ reference history
void BleedReference::prepare(int blockSize, int partitions) {
    B = blockSize;
    P = std::max(1, partitions);
    K = B + 1;
    fft.init(2 * B);
    frame.assign((size_t) (2 * B), 0.0f);
    spec.assign((size_t) (P * K), cpx());
    pow.assign((size_t) K, 0.0f);
    raw.assign((size_t) K, 0.0f);
    sum.assign((size_t) K, 0.0f);
    clear();
}

void BleedReference::clear() {
    std::fill(frame.begin(), frame.end(), 0.0f);
    std::fill(spec.begin(), spec.end(), cpx());
    std::fill(pow.begin(), pow.end(), 0.0f);
    std::fill(raw.begin(), raw.end(), 0.0f);
    std::fill(sum.begin(), sum.end(), 0.0f);
    sinceRefresh = 0;
    fill = 0.0;
    pushes = 0;
    head = 0;
    energy = 0;
    reg = 1.0e-12f;
}

void BleedReference::push(const float* x) {
    std::copy(frame.begin() + B, frame.end(), frame.begin());
    std::copy(x, x + B, frame.begin() + B);
    head = (head + 1) % P;
    cpx* X = spec.data() + (size_t) (head * K);
    for (int k = 0; k < K; ++k) sum[(size_t) k] -= norm2(X[k]);    // the block that drops out
    fft.forward(frame.data(), X);
    for (int k = 0; k < K; ++k) sum[(size_t) k] = std::max(0.0f, sum[(size_t) k] + norm2(X[k]));
    if (++sinceRefresh >= 4 * P) {   // no float drift
        sinceRefresh = 0;
        std::fill(sum.begin(), sum.end(), 0.0f);
        for (int p = 0; p < P; ++p) {
            const cpx* Y = spec.data() + (size_t) (p * K);
            for (int k = 0; k < K; ++k) sum[(size_t) k] += norm2(Y[k]);
        }
    }
    double e = 0;
    for (int i = 0; i < B; ++i) e += (double) x[i] * x[i];
    energy = e;
    // smoothed power per bin, bias-corrected while the average is still filling up
    // (otherwise the first blocks would be normalised by a far too small power)
    const double ss = 0.35 / P;
    ++pushes;
    fill = 1.0 - (1.0 - fill) * (1.0 - ss);
    double mean = 0;
    for (int k = 0; k < K; ++k) {
        raw[(size_t) k] = (float) ((1.0 - ss) * raw[(size_t) k] + ss * norm2(X[k]));
        pow[(size_t) k] = (float) (raw[(size_t) k] / fill);
        mean += pow[(size_t) k];
    }
    mean /= K;
    // Bins where the instrumental has (almost) no energy must not get large steps.
    reg = (float) std::max(1.0e-6 * mean, 2.0 * B * 1.0e-10);
}

// ------------------------------------------------------------------ canceller
void BleedCanceller::prepare(int blockSize, int partitions, double sampleRate) {
    B = blockSize;
    P = std::max(1, partitions);
    K = B + 1;
    M = 2 * B;
    fft.init(M);
    Wf.assign((size_t) (P * K), cpx());
    Wb.assign((size_t) (P * K), cpx());
    acc.assign((size_t) K, cpx());
    Eb.assign((size_t) K, cpx());
    Dk.assign((size_t) K, cpx());
    Yk.assign((size_t) K, cpx());
    cohDY.assign((size_t) K, cpx());
    for (auto* v : { &cohYY, &cohDD, &coh }) v->assign((size_t) K, 0.0f);
    cohAvg = 1.0 - std::exp(-(double) B / (0.3 * sampleRate));   // ~0.3 s of silences
    tmp.assign((size_t) M, 0.0f);
    for (auto* v : { &yf, &yb, &ef, &eb, &eo, &fade }) v->assign((size_t) B, 0.0f);
    mu.assign((size_t) K, 0.0f);
    for (int i = 0; i < B; ++i) fade[(size_t) i] = (float) (0.5 - 0.5 * std::cos(kPi * (i + 0.5) / B));
    sampleRateHz = sampleRate;
    rhoAvg = 1.0 - std::exp(-(double) B / (0.5 * sampleRate));   // ~0.5 s
    holdBlocks = (int) std::lround(0.1 * sampleRate / B);
    resetFilter();
}

void BleedCanceller::resetFilter() {
    std::fill(Wf.begin(), Wf.end(), cpx());
    std::fill(Wb.begin(), Wb.end(), cpx());
    Davg1 = Davg2 = Dvar1 = Dvar2 = 0;
    sumAdapt = 0;
    adapted = learnt = false;
    blocks = 0;
    rhoInit = false;
    rhoMean = 0;
    talkHold = suspect = 0;
    std::fill(cohDY.begin(), cohDY.end(), cpx());
    for (auto* v : { &cohYY, &cohDD, &coh }) std::fill(v->begin(), v->end(), 0.0f);
    cohCount = 0;
}

void BleedCanceller::filterOutput(const BleedReference& ref, const std::vector<cpx>& W, float* y) {
    std::fill(acc.begin(), acc.end(), cpx());
    for (int p = 0; p < P; ++p) {
        const cpx* X = ref.spectrum(p);
        const cpx* w = W.data() + (size_t) (p * K);
        for (int k = 0; k < K; ++k) acc[(size_t) k] += cmul(w[k], X[k]);
    }
    fft.inverse(acc.data(), tmp.data());
    std::copy(tmp.begin() + B, tmp.end(), y);
}

void BleedCanceller::spectrumOfBlock(const float* x, cpx* out) {
    std::fill(tmp.begin(), tmp.begin() + B, 0.0f);
    std::copy(x, x + B, tmp.begin() + B);
    fft.forward(tmp.data(), out);
}

void BleedCanceller::process(const BleedReference& ref, const float* d, float* err, float* echo, bool nearEnd) {
    filterOutput(ref, Wf, yf.data());
    filterOutput(ref, Wb, yb.data());

    double Sff = 0, See = 0, Dbf = 0, Sdd = 0, Syf = 0;
    for (int i = 0; i < B; ++i) {
        ef[(size_t) i] = d[i] - yf[(size_t) i];
        eb[(size_t) i] = d[i] - yb[(size_t) i];
        Sff += (double) ef[(size_t) i] * ef[(size_t) i];
        See += (double) eb[(size_t) i] * eb[(size_t) i];
        Syf += (double) yf[(size_t) i] * yf[(size_t) i];
        const double df = (double) yb[(size_t) i] - yf[(size_t) i];
        Dbf += df * df;
        Sdd += (double) d[i] * d[i];
    }
    if (! std::isfinite(Sff) || ! std::isfinite(See) || Sff > 1.0e4 * (Sdd + 1.0e-6 * B)) {
        // should never happen; never let a bad filter reach the output
        ++statReset;
        resetFilter();
        for (int i = 0; i < B; ++i) { err[i] = d[i]; echo[i] = 0.0f; }
        micEnergy = errEnergy = Sdd; echoEnergy = 0;
        learnt = false;
        return;
    }
    Dbf += 1.0e-12 * B;

    // ---- double talk. The bleed path is fixed, so once the filter has converged the error
    // stays at a fairly steady ratio to the estimated bleed, whatever the music does; when the
    // singer comes in, the error jumps far above it within the same block. This catches the
    // attacks before the level boundary of the engine does; a short hold covers the notes.
    const bool refOn = ref.lastEnergy() >= 1.0e-9 * B;     // silent instrumental: nothing to learn
    if (refOn && adapted) {
        const double rho = 10.0 * std::log10((Sff + 1.0e-20) / (Syf + 1.0e-20));
        if (! rhoInit) { rhoMean = rho; rhoInit = true; }
        if (rho > rhoMean + 15.0) talkHold = holdBlocks;
        else if (talkHold > 0) --talkHold;
        // a jump that lasts while the engine hears no singing is the path that changed (the
        // singer moved): accept the new ratio and learn again
        suspect = (talkHold > 0 && ! nearEnd) ? suspect + 1 : 0;
        if (suspect > 5 * holdBlocks) { rhoMean = rho; talkHold = 0; suspect = 0; }
        if (talkHold == 0 && ! nearEnd) rhoMean += rhoAvg * (std::min(rho, rhoMean + 15.0) - rhoMean);
    }
    // Only the silences can tell which filter is better: under the voice both errors are made
    // of the voice and their difference is noise. While the singer sings, nothing changes.
    const bool quiet = refOn && ! nearEnd && talkHold == 0;
    if (nearEnd) ++statNear; else if (talkHold > 0) ++statTalk;

    // ---- two-path: copy background -> foreground only when it is clearly better
    bool faded = false;
    if (quiet) {
        const double diff = Sff - See;
        Davg1 = 0.6 * Davg1 + 0.4 * diff;
        Davg2 = 0.85 * Davg2 + 0.15 * diff;
        Dvar1 = 0.36 * Dvar1 + 0.16 * Sff * Dbf;
        Dvar2 = 0.7225 * Dvar2 + 0.0225 * Sff * Dbf;
        const bool updateFg = diff * std::abs(diff) > Sff * Dbf
                           || Davg1 * std::abs(Davg1) > 0.5 * Dvar1
                           || Davg2 * std::abs(Davg2) > 0.25 * Dvar2;
        if (updateFg) {
            Davg1 = Davg2 = Dvar1 = Dvar2 = 0;
            ++statFg;
            std::copy(Wb.begin(), Wb.end(), Wf.begin());
            for (int i = 0; i < B; ++i) {
                const float f = fade[(size_t) i];
                eo[(size_t) i] = (1.0f - f) * ef[(size_t) i] + f * eb[(size_t) i];
            }
            faded = true;
        } else {
            const bool resetBg = -diff * std::abs(diff) > 4.0 * Sff * Dbf
                              || -Davg1 * std::abs(Davg1) > 4.0 * Dvar1
                              || -Davg2 * std::abs(Davg2) > 4.0 * Dvar2;
            if (resetBg) {
                ++statBgReset;
                std::copy(Wf.begin(), Wf.end(), Wb.begin());
                std::copy(ef.begin(), ef.end(), eb.begin());
                Davg1 = Davg2 = Dvar1 = Dvar2 = 0;
            }
        }
    }
    if (! faded) std::copy(ef.begin(), ef.end(), eo.begin());

    double SeeO = 0, SyyO = 0;
    for (int i = 0; i < B; ++i) {
        const float e = eo[(size_t) i], y = d[i] - e;
        err[i] = e;
        echo[i] = y;
        SeeO += (double) e * e;
        SyyO += (double) y * y;
    }
    micEnergy = Sdd;
    errEnergy = SeeO;
    echoEnergy = SyyO;

    // While the singer sings the filter does not learn: the voice is far louder than the
    // bleed, any step would add more error than it removes. Head movements are followed in
    // the next silence.
    learnt = quiet;
    if (! quiet) { ++blocks; return; }
    ++statLearn;

    // ---- background update: NLMS normalised by the energy of the instrumental over the whole
    // filter length, per bin (music is full of attacks: a smoothed power would let a kick blow
    // the filter up). Only the silences teach it, so it has to learn fast; what the noise
    // makes it miss is taken care of by the residual suppression of the engine.
    // Coherence per bin between the mic and the filter's own estimate of the bleed, over the
    // silences (same window for both). Where the bleed is real and learnt, the estimate explains
    // the mic: ~1 (or bleed / (bleed + noise)); where the mic only holds air or hum, whatever
    // the filter picked up is unrelated to it: ~0. Until the filter has had time to learn,
    // every bin learns at full speed; a small floor lets a bin start again if the music changes.
    spectrumOfBlock(d, Dk.data());
    spectrumOfBlock(yb.data(), Yk.data());
    {
        const float a = (float) cohAvg;
        ++cohCount;
        const double n = std::min((double) cohCount, (2.0 - cohAvg) / cohAvg);   // averages so far
        const float bias = (float) (1.0 / n);
        for (int k = 0; k < K; ++k) {
            cohDY[(size_t) k] += a * (cmulConj(Yk[(size_t) k], Dk[(size_t) k]) - cohDY[(size_t) k]);
            cohYY[(size_t) k] += a * (norm2(Yk[(size_t) k]) - cohYY[(size_t) k]);
            cohDD[(size_t) k] += a * (norm2(Dk[(size_t) k]) - cohDD[(size_t) k]);
            const float c2 = norm2(cohDY[(size_t) k]) / (cohYY[(size_t) k] * cohDD[(size_t) k] + 1.0e-30f);
            coh[(size_t) k] = ! adapted || n < 8.0 ? 1.0f
                            : std::clamp((c2 - bias) / (1.0f - bias), 0.05f, 1.0f);
        }
    }

    spectrumOfBlock(eb.data(), Eb.data());
    const float reg = ref.regulariser() * (float) P;
    const float* px = ref.tapPower();
    const float rate = 0.5f;
    for (int k = 0; k < K; ++k) mu[(size_t) k] = rate * coh[(size_t) k] / (px[k] + reg);
    sumAdapt += rate;
    if (! adapted && sumAdapt > 3.0 * P) adapted = true;
    const float leak = (float) (1.0 - std::exp(-(double) B / (3.0 * sampleRateHz)));   // ~3 s
    for (int p = 0; p < P; ++p) {
        const cpx* X = ref.spectrum(p);
        cpx* w = Wb.data() + (size_t) (p * K);
        for (int k = 0; k < K; ++k)
            w[k] = w[k] * (1.0f - leak * (1.0f - coh[(size_t) k])) + mu[(size_t) k] * cmulConj(X[k], Eb[(size_t) k]);
    }
    // keep one partition per block a true (non-circular) filter of B taps
    cpx* wc = Wb.data() + (size_t) ((blocks % P) * K);
    fft.inverse(wc, tmp.data());
    std::fill(tmp.begin() + B, tmp.end(), 0.0f);
    fft.forward(tmp.data(), wc);
    ++blocks;
}

} // namespace dmd
