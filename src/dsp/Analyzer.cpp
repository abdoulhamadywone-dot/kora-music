// Diagnostic Musique Tempo — analysis engine
#include "Analyzer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace tempo {

static constexpr float kPi = 3.14159265358979f;
static constexpr int kChromaEvery = 8;          // a chroma frame every 8 onset frames (about 23 per second)
static constexpr int kChromaLen = 8;            // its window: 8 onset windows (about 340 ms)
static constexpr int kMeanLen = 48;              // local mean of the onset curve (about 0.25 s)
static constexpr size_t kMaxOnset = 1u << 16;    // 6 minutes of onset curve at 187 frames per second

void Analyzer::prepare(double sampleRate) {
    sr = sampleRate > 1000.0 ? sampleRate : 48000.0;
    hop = 64;
    while (sr / hop > 260.0) hop *= 2;
    N = 8 * hop;
    fr = sr / hop;
    uint32_t size = 1;
    while (size < (uint32_t) (sr * 8.0)) size <<= 1;
    fifo.assign(size, 0.0f);
    fifoMask = size - 1;
    
    reset();
}

void Analyzer::reset() {
    const int Nc = kChromaLen * N;
    frameBuf.assign((size_t) Nc, 0.0f);   // history: the long chroma window, the onset frame is its end
    winN.resize((size_t) N); winNc.resize((size_t) Nc);
    for (int i = 0; i < N; ++i) winN[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * kPi * (float) i / (float) N);
    for (int i = 0; i < Nc; ++i) winNc[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * kPi * (float) i / (float) Nc);
    frameFill = 0;
    spec.assign((size_t) Nc, {});
    mag.assign((size_t) Nc / 2 + 1, 0.0f);
    // bands for the onsets: 40 bands, 30 Hz .. 16 kHz, log spaced
    const double fmax = std::min(16000.0, 0.45 * sr);
    bandOf.assign((size_t) N / 2 + 1, -1);
    for (int i = 1; i <= N / 2; ++i) {
        const double f = i * sr / N;
        if (f < 30.0 || f > fmax) continue;
        bandOf[(size_t) i] = std::min(numBands - 1, (int) (numBands * std::log(f / 30.0) / std::log(fmax / 30.0)));
    }
    bandE.assign((size_t) numBands, 0.0f);
    prevL.assign((size_t) numBands, 0.0f);
    refLevel = 1.0e-6f;
    onset.clear();
    onset.reserve(8192);
    meanBuf.assign(kMeanLen, 0.0f);
    meanSum = 0.0; meanPos = 0;
    chroma.fill(0.0); chromaTotal = 0.0;
    frames = lastEstimate = voicedFrames = 0;
    lastBpm = 0.0f;
    aHasTempo.store(false); aHasKey.store(false); aBpm.store(0.0f); aConf.store(0.0f);
    aKeyConf.store(0.0f); aSeconds.store(0.0f); aKey.store(0); aMinor.store(false);
    rpos.store(wpos.load());
    resetRequested.store(false);
}

void Analyzer::push(const float* mono, int n) {
    uint32_t w = wpos.load(std::memory_order_relaxed);
    const uint32_t r = rpos.load(std::memory_order_acquire);
    const uint32_t space = (uint32_t) fifo.size() - (w - r) - 1;
    n = std::min<int>(n, (int) space);
    for (int i = 0; i < n; ++i) fifo[(size_t) ((w + (uint32_t) i) & fifoMask)] = mono[i];
    wpos.store(w + (uint32_t) n, std::memory_order_release);
}

bool Analyzer::work() {
    if (resetRequested.load()) reset();
    const uint32_t w = wpos.load(std::memory_order_acquire);
    uint32_t r = rpos.load(std::memory_order_relaxed);
    float tmp[1024];
    while (r != w) {
        const int n = (int) std::min<uint32_t>(1024u, w - r);
        for (int i = 0; i < n; ++i) tmp[i] = fifo[(size_t) ((r + (uint32_t) i) & fifoMask)];
        r += (uint32_t) n;
        rpos.store(r, std::memory_order_release);
        feed(tmp, n);
    }
    // a new estimate every second of music, once there are 5 seconds
    if (voicedFrames > (int64_t) (5.0 * fr) && frames - lastEstimate >= (int64_t) fr) {
        lastEstimate = frames;
        estimate();
        return true;
    }
    return false;
}

void Analyzer::feed(const float* mono, int n) {
    const int Nc = kChromaLen * N;
    for (int i = 0; i < n; ++i) {
        // the history keeps the last Nc samples, oldest first (a shift every hop)
        frameBuf[(size_t) (Nc - hop + frameFill)] = std::isfinite(mono[i]) ? mono[i] : 0.0f;
        if (++frameFill == hop) {
            frameFill = 0;
            analyseFrame();
            std::move(frameBuf.begin() + hop, frameBuf.end(), frameBuf.begin());
        }
    }
}

// e^(-2 pi i k / n) for k < n / 2, computed once per size (and per thread)
static const std::vector<std::complex<float>>& twiddles(size_t n) {
    thread_local std::vector<std::pair<size_t, std::vector<std::complex<float>>>> tables;
    for (auto& t : tables) if (t.first == n) return t.second;
    std::vector<std::complex<float>> t(n / 2);
    for (size_t k = 0; k < n / 2; ++k) {
        const double ang = -2.0 * 3.14159265358979 * (double) k / (double) n;
        t[k] = { (float) std::cos(ang), (float) std::sin(ang) };
    }
    tables.emplace_back(n, std::move(t));
    return tables.back().second;
}

void Analyzer::fft(std::vector<std::complex<float>>& a, bool inverse) {
    // iterative radix-2, with the twiddle factors of each size computed once
    const size_t n = a.size();
    const auto& tw = twiddles(n);
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t step = n / len;
        for (size_t i = 0; i < n; i += len)
            for (size_t j = 0; j < len / 2; ++j) {
                // complex product written out (std::complex's checks for infinities are slow)
                const float wr = tw[j * step].real(), wi = inverse ? -tw[j * step].imag() : tw[j * step].imag();
                const auto x = a[i + j + len / 2];
                const float vr = x.real() * wr - x.imag() * wi, vi = x.real() * wi + x.imag() * wr;
                const auto u = a[i + j];
                a[i + j] = { u.real() + vr, u.imag() + vi };
                a[i + j + len / 2] = { u.real() - vr, u.imag() - vi };
            }
    }
}

// spectrum of n real samples (bins 0..n/2), through a complex FFT of half the size
void Analyzer::realFft(const float* x, int n, std::vector<std::complex<float>>& out) {
    const int h = n / 2;
    work2.resize((size_t) h);
    for (int k = 0; k < h; ++k) work2[(size_t) k] = { x[2 * k], x[2 * k + 1] };
    fft(work2, false);
    out.resize((size_t) h + 1);
    const auto& tw = twiddles((size_t) n);
    out[0] = { work2[0].real() + work2[0].imag(), 0.0f };
    out[(size_t) h] = { work2[0].real() - work2[0].imag(), 0.0f };
    for (int k = 1; k < h; ++k) {
        const auto a = work2[(size_t) k], b = std::conj(work2[(size_t) (h - k)]);
        const auto e = 0.5f * (a + b), o = 0.5f * (a - b);
        const float wr = tw[(size_t) k].real(), wi = tw[(size_t) k].imag();
        // X[k] = E[k] + W^k * O[k] / i   (O[k] / i = (o.imag, -o.real))
        const float orr = o.imag(), oi = -o.real();
        out[(size_t) k] = { e.real() + wr * orr - wi * oi, e.imag() + wr * oi + wi * orr };
    }
}

void Analyzer::analyseFrame() {
    const int Nc = kChromaLen * N;
    ++frames;
    // ---- loudness of this hop (silence counts for nothing)
    double e = 0;
    for (int i = Nc - hop; i < Nc; ++i) e += (double) frameBuf[(size_t) i] * frameBuf[(size_t) i];
    const bool sounding = e / hop > 1.0e-7;     // about -70 dBFS
    if (sounding) ++voicedFrames;

    // ---- onsets: spectral flux of 40 log bands on the last N samples
    winBuf.resize((size_t) N);
    for (int i = 0; i < N; ++i) winBuf[(size_t) i] = frameBuf[(size_t) (Nc - N + i)] * winN[(size_t) i];
    realFft(winBuf.data(), N, spec);
    std::fill(bandE.begin(), bandE.end(), 0.0f);
    float total = 0.0f;
    for (int i = 1; i <= N / 2; ++i) {
        const float p = std::norm(spec[(size_t) i]);
        total += p;
        const int b = bandOf[(size_t) i];
        if (b >= 0) bandE[(size_t) b] += p;
    }
    refLevel = std::max(total, refLevel * 0.9995f);
    const float floor = 1.0e-7f * refLevel + 1.0e-12f;
    float flux = 0.0f;
    for (int b = 0; b < numBands; ++b) {
        const float L = std::log(floor + bandE[(size_t) b]);
        if (frames > 1) flux += std::max(0.0f, L - prevL[(size_t) b]);
        prevL[(size_t) b] = L;
    }
    if (!sounding) flux = 0.0f;
    meanSum += flux - meanBuf[(size_t) meanPos];
    meanBuf[(size_t) meanPos] = flux;
    meanPos = (meanPos + 1) % kMeanLen;
    const float o = std::max(0.0f, flux - (float) (meanSum / kMeanLen));
    if (onset.size() >= kMaxOnset) onset.erase(onset.begin(), onset.begin() + (long) (kMaxOnset / 2));
    onset.push_back(o);

    // ---- notes: a long window every 4 hops, spectral peaks folded into 12 notes
    if (sounding && frames % kChromaEvery == 0) {
        winBuf.resize((size_t) Nc);
        for (int i = 0; i < Nc; ++i) winBuf[(size_t) i] = frameBuf[(size_t) i] * winNc[(size_t) i];
        realFft(winBuf.data(), Nc, spec);
        for (int i = 0; i <= Nc / 2; ++i) mag[(size_t) i] = std::abs(spec[(size_t) i]);
        const int lo = std::max(2, (int) (40.0 * Nc / sr)), hi = std::min(Nc / 2 - 2, (int) (4200.0 * Nc / sr));
        float frameMax = 1.0e-12f;
        for (int i = lo; i <= hi; ++i) frameMax = std::max(frameMax, mag[(size_t) i]);
        std::array<double, 12> c {};
        for (int i = lo; i <= hi; ++i) {
            const float m = mag[(size_t) i];
            if (m < mag[(size_t) i - 1] || m < mag[(size_t) i + 1] || m < 0.01f * frameMax) continue;
            // peak position between bins
            const float a = std::log(mag[(size_t) i - 1] + 1e-12f), b = std::log(m + 1e-12f), d = std::log(mag[(size_t) i + 1] + 1e-12f);
            const float den = a - 2.0f * b + d;
            const float off = std::fabs(den) > 1e-9f ? std::clamp(0.5f * (a - d) / den, -0.5f, 0.5f) : 0.0f;
            const double f = ((double) i + off) * sr / Nc;
            const double p = 12.0 * std::log2(f / 440.0) + 69.0;
            const double rp = std::round(p);
            const double dev = std::fabs(p - rp);
            if (dev > 0.4) continue;
            const int pc = (((int) rp % 12) + 12) % 12;
            double w = std::sqrt((double) (m / frameMax)) * (1.0 - dev * 1.5);
            if (f < 250.0) w *= 2.0;                       // the bass shows the key note
            c[(size_t) pc] += w;
        }
        double s = 0; for (double v : c) s += v;
        if (s > 0) for (int k = 0; k < 12; ++k) chroma[(size_t) k] += c[(size_t) k] / s;   // every frame counts the same
        chromaTotal += 1.0;
    }
}

void Analyzer::estimate() {
    estimateTempo();
    estimateKey();
    aSeconds.store((float) (voicedFrames / fr));
}

void Analyzer::estimateTempo() {
    const size_t len = onset.size();
    if (len < (size_t) (4.0 * fr)) return;
    // autocorrelation of the onset curve (mean removed), through the FFT
    size_t n = 1;
    while (n < 2 * len) n <<= 1;
    std::vector<std::complex<float>> a(n);
    double mean = 0;
    for (float v : onset) mean += v;
    mean /= (double) len;
    for (size_t i = 0; i < len; ++i) a[i] = { (float) (onset[i] - mean), 0.0f };
    fft(a, false);
    for (auto& v : a) v = { std::norm(v), 0.0f };
    fft(a, true);
    const size_t maxLag = std::min(len / 2, (size_t) (14.0 * fr));   // at least half of the curve overlaps
    std::vector<float> acf(maxLag + 1);
    const float a0 = a[0].real() / (float) len;
    if (a0 <= 0.0f) return;
    for (size_t k = 0; k <= maxLag; ++k) acf[k] = a[k].real() / (float) (len - k) / a0;
    auto at = [&](double lag) {
        if (lag < 0 || lag >= (double) maxLag) return 0.0f;
        const size_t i = (size_t) lag;
        const float f = (float) (lag - (double) i);
        return acf[i] * (1.0f - f) + acf[i + 1] * f;
    };
    // the comb: the onsets 1..M beats later (M as many as fit, up to 16)
    auto comb = [&](double bpm, int maxM) {
        const double P = 60.0 * fr / bpm;
        const int M = std::min(maxM, (int) ((double) maxLag / P));
        if (M < 2) return -1.0f;
        float s = 0.0f;
        for (int m = 1; m <= M; ++m) s += at(m * P);
        return s / (float) M;
    };
    // the usual tempi count a little more (60..200 BPM, centre 100, wide)
    auto prior = [](double bpm) { const double o = std::log2(bpm / 100.0); return (float) std::exp(-0.5 * o * o / (0.9 * 0.9)); };
    double best = 0; float bestScore = -1e9f;
    std::vector<float> scores;
    for (double b = 60.0; b <= 200.0; b += 0.05) {
        const float s = comb(b, 16);
        scores.push_back(s);
        const float w = s * (0.6f + 0.4f * prior(b));
        if (w > bestScore) { bestScore = w; best = b; }
    }
    if (best <= 0.0) return;
    // between a tempo and its half / double, the comb itself decides when it is clear
    for (double alt : { best * 2.0, best * 0.5 }) {
        if (alt < 60.0 || alt > 200.0) continue;
        double ab = alt; float as = -1e9f;
        for (double b = alt - 1.0; b <= alt + 1.0; b += 0.02) { const float s = comb(b, 16); if (s > as) { as = s; ab = b; } }
        const float sb = comb(best, 16);
        if (as > sb * 1.15f) best = ab;
    }
    // precision: around the winner, as many beats as the curve holds
    double fine = best; float fs = -1e9f;
    for (double b = best - 0.6; b <= best + 0.6; b += 0.005) { const float s = comb(b, 48); if (s > fs) { fs = s; fine = b; } }
    // how clear the peak is
    std::vector<float> sorted = scores;
    std::sort(sorted.begin(), sorted.end());
    const float median = sorted[sorted.size() / 2];
    // how clear the beat is: the onsets really come back every beat (not chance), and stand out
    const float conf = std::clamp((fs - 0.04f) / 0.25f, 0.0f, 1.0f) * std::clamp((fs - median) / (std::fabs(fs) + 1.0e-6f), 0.0f, 1.0f);
    if (std::getenv("TEMPO_DEBUG")) std::fprintf(stderr, "comb %.3f median %.3f\n", fs, median);
    lastBpm = (float) fine;
    aBpm.store((float) fine);
    aConf.store(conf);
    aHasTempo.store(true);
}

void Analyzer::estimateKey() {
    if (chromaTotal < 20.0) return;
    // key profiles: the weight of each note in a key. The key note counts most (with the bass, it is
    // what separates La mineur from Do majeur); the minor accepts the natural 7th (common in rap, afro,
    // pop) as well as the raised one
    static const double maj[12] = { 6.5, 2.0, 3.5, 2.0, 4.5, 4.0, 2.0, 5.0, 2.0, 3.5, 2.0, 3.0 };
    static const double mnr[12] = { 6.5, 2.0, 3.5, 4.5, 2.0, 4.0, 2.0, 5.0, 3.5, 2.0, 3.0, 2.8 };
    double cm = 0; for (double v : chroma) cm += v; cm /= 12.0;
    auto corr = [&](const double* prof, int key) {
        double pm = 0; for (int i = 0; i < 12; ++i) pm += prof[i]; pm /= 12.0;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) {
            const double x = chroma[(size_t) ((i + key) % 12)] - cm, y = prof[i] - pm;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return sxy / std::sqrt(sxx * syy + 1e-12);
    };
    double best = -2, second = -2; int bk = 0; bool bm = false;
    for (int k = 0; k < 12; ++k)
        for (int mi = 0; mi < 2; ++mi) {
            const double c = corr(mi ? mnr : maj, k);
            if (c > best) { second = best; best = c; bk = k; bm = mi != 0; }
            else if (c > second) second = c;
        }
    if (std::getenv("TEMPO_DEBUG")) { std::fprintf(stderr, "chroma:"); for (double v : chroma) std::fprintf(stderr, " %.0f", v); std::fprintf(stderr, "\n"); }
    aKey.store(bk);
    aMinor.store(bm);
    aKeyConf.store((float) std::clamp((best - second) * 5.0 + 0.3 * best, 0.0, 1.0));
    aHasKey.store(true);
}

Result Analyzer::result() const {
    Result r;
    r.hasTempo = aHasTempo.load();
    r.bpm = aBpm.load();
    r.confidence = aConf.load();
    r.hasKey = aHasKey.load();
    r.key = aKey.load();
    r.minor = aMinor.load();
    r.keyConfidence = aKeyConf.load();
    r.seconds = aSeconds.load();
    return r;
}

} // namespace tempo
