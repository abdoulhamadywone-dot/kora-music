// Diagnostic Musique Denoise — offline tests of the processing engine.
//
// Synthetic recording sessions (a singer plus hiss, mains hum, rumble, headphone bleed of an
// instrumental, people talking between the phrases) are analysed and cleaned. The tests
// check that each problem is found and removed, and above all that the voice comes out
// untouched: level, onsets, no "musical noise", no clicks, exact latency, identical output
// whatever the host block size.
//
// Usage: dmd_tests [outDir] [voice.wav]   (voice.wav: optional real vocal for extra renders)
#include "../src/dsp/Engine.h"
#include "TestUtil.h"
#include <array>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <map>
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
#include <xmmintrin.h>
#endif

using namespace dmd;
using tu::Phrase;

static int failures = 0;
static const bool onCI = std::getenv("GITHUB_ACTIONS") != nullptr;
#define CHECK(cond, ...) do { \
    if (!(cond)) { ++failures; std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); \
                   if (onCI) { std::printf("::error title=DSP test::" __VA_ARGS__); std::printf("\n"); } } \
    else { std::printf("  ok:   " __VA_ARGS__); std::printf("\n"); } } while (0)

using Chans = std::vector<std::vector<float>>;

static Chans run(Engine& e, const Params& p, const Chans& in, const Chans* side, int block,
                 double* seconds = nullptr, std::function<void(size_t, Params&)> automate = nullptr) {
    const size_t n = in[0].size();
    const int nc = (int) in.size();
    Chans out = in;
    Chans sideBuf;
    if (side) sideBuf = *side;
    std::vector<float*> io((size_t) nc);
    std::vector<const float*> sp(side ? side->size() : 0);
    Params cur = p;
    std::mt19937 rng(99);
    auto t0 = std::chrono::high_resolution_clock::now();
    for (size_t pos = 0; pos < n;) {
        int bs = block > 0 ? block : 1 + (int) (rng() % 700);
        const int m = (int) std::min<size_t>((size_t) bs, n - pos);
        if (automate) automate(pos, cur);
        e.setParams(cur);
        for (int c = 0; c < nc; ++c) io[(size_t) c] = out[(size_t) c].data() + pos;
        for (size_t s = 0; s < sp.size(); ++s) sp[s] = sideBuf[s].data() + pos;
        e.process(io.data(), nc, sp.empty() ? nullptr : sp.data(), (int) sp.size(), m);
        pos += (size_t) m;
    }
    if (seconds) *seconds = std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - t0).count();
    return out;
}

static void showStats(const char* what, const Report& r) {
    std::printf("  [%s] noise %.1f lead %.1f bg %.1f | active %.0f%% (q10 rule %.0f%%) amb %.1f | hfFlux %.2f midFlux %.2f | music %d"
                " | rumble %.1f (+%.1f) | bleed %.1f cancel %.1f match %.2f | flat %.1f act.flat %.1f\n",
                what, r.noiseDb, r.leadDb, r.backgroundDb, r.ambiencePercent, r.gapActivePercent, r.ambienceDb, r.hfFlux, r.midFlux,
                r.musicInGaps, r.rumbleDb, r.rumbleAboveDb, r.bleedDb, r.bleedCancelDb, r.bleedMatch, r.flatnessDb, r.activeFlatnessDb);
}

static Report analyse(Engine& e, const Chans& in, const Chans* side) {
    e.startAnalysis();
    run(e, Params(), in, side, 512);
    e.stopAnalysis();
    float z[1] = { 0.0f };
    float* io[2] = { z, z };
    e.process(io, 1, nullptr, 0, 1);
    const Report r = e.getReport();
    e.reset();
    return r;
}

// output shifted back by the latency
static std::vector<float> aligned(const std::vector<float>& y, int lat) {
    std::vector<float> a(y.size(), 0.0f);
    for (size_t i = 0; i + (size_t) lat < y.size(); ++i) a[i] = y[i + (size_t) lat];
    return a;
}

// masks: well inside the phrases / well inside the silences
static std::vector<uint8_t> inside(const std::vector<uint8_t>& voiced, double sr, bool wantVoiced, double margin, double skipStart) {
    const size_t n = voiced.size(), m = (size_t) (margin * sr);
    std::vector<uint8_t> r(n, 0);
    for (size_t i = (size_t) (skipStart * sr); i < n; ++i) {
        bool ok = true;
        const size_t a = i >= m ? i - m : 0, b = std::min(n - 1, i + m);
        for (size_t j = a; j <= b && ok; j += 64) ok = (voiced[j] != 0) == wantVoiced;
        ok = ok && ((voiced[a] != 0) == wantVoiced) && ((voiced[b] != 0) == wantVoiced);
        r[i] = ok ? 1 : 0;
    }
    // trailing samples cut by the latency shift
    return r;
}

static double rmsDb(const std::vector<float>& x, const std::vector<uint8_t>& mask, size_t endCut = 0) {
    double e = 0; size_t c = 0;
    for (size_t i = 0; i + endCut < x.size(); ++i) if (mask[i]) { e += (double) x[i] * x[i]; ++c; }
    return tu::powToDb(e / std::max<size_t>(1, c));
}

static double diffDb(const std::vector<float>& a, const std::vector<float>& ref, const std::vector<uint8_t>& mask, size_t endCut) {
    double e = 0, r = 0;
    for (size_t i = 0; i + endCut < a.size(); ++i)
        if (mask[i]) { const double d = (double) a[i] - ref[i]; e += d * d; r += (double) ref[i] * ref[i]; }
    return tu::powToDb(e / std::max(r, 1e-30));
}

// What is heard, not the waveform: distance between the magnitude spectra of `a` and `ref`
// (2048-point Hann frames) over frames inside `mask`, relative to `ref` (dB, lower = closer).
// A narrow notch turns the phase near its frequency without changing what is heard; this
// measure ignores that and still counts any noise left or any part of the voice taken away.
static double specDiffDb(const std::vector<float>& a, const std::vector<float>& ref, const std::vector<uint8_t>& mask, size_t endCut) {
    const int F = 2048;
    RealFft fft; fft.init(F);
    std::vector<float> win(F), fa(F), fr(F);
    for (int i = 0; i < F; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * (float) M_PI * i / F);
    std::vector<cpx> A((size_t) F / 2 + 1), R((size_t) F / 2 + 1);
    double e = 0, r = 0;
    for (size_t s = 0; s + F + endCut < a.size(); s += F / 4) {
        if (! mask[s + F / 2]) continue;
        for (int i = 0; i < F; ++i) { fa[(size_t) i] = a[s + (size_t) i] * win[(size_t) i]; fr[(size_t) i] = ref[s + (size_t) i] * win[(size_t) i]; }
        fft.forward(fa.data(), A.data());
        fft.forward(fr.data(), R.data());
        for (size_t k = 1; k < A.size(); ++k) {
            const double ma = std::abs(A[k]), mr = std::abs(R[k]);
            e += (ma - mr) * (ma - mr);
            r += mr * mr;
        }
    }
    return tu::powToDb(e / std::max(r, 1e-30));
}

// Level (dB) per octave-ish band over 2048-sample frames whose middle is inside `mask`.
static const double kBandEdges[10] = { 0, 100, 200, 400, 800, 1600, 3200, 6400, 12800, 1.0e9 };
static std::vector<double> bandLevels(const std::vector<float>& x, double sr, const std::vector<uint8_t>& mask, size_t endCut) {
    const int F = 2048;
    RealFft fft; fft.init(F);
    std::vector<float> win(F), fr(F);
    for (int i = 0; i < F; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * (float) M_PI * i / F);
    std::vector<cpx> X((size_t) F / 2 + 1);
    std::vector<double> band(9, 0.0);
    size_t count = 0;
    for (size_t s = 0; s + F + endCut < x.size(); s += F) {
        if (! mask[s + F / 2]) continue;
        for (int i = 0; i < F; ++i) fr[(size_t) i] = x[s + (size_t) i] * win[(size_t) i];
        fft.forward(fr.data(), X.data());
        for (int k = 1; k <= F / 2; ++k) {
            const double f = k * sr / F;
            int b = 0;
            while (b < 8 && f >= kBandEdges[b + 1]) ++b;
            band[(size_t) b] += norm2(X[(size_t) k]);
        }
        ++count;
    }
    for (double& b : band) b = 10.0 * std::log10(b / (double) std::max<size_t>(1, count) + 1e-30);
    return band;
}

// median per-frame level change (dB) of `y` against `ref` over frames inside `mask`
static double frameLevelChange(const std::vector<float>& y, const std::vector<float>& ref, const std::vector<uint8_t>& mask, size_t endCut) {
    std::vector<double> d;
    const size_t F = 2048;
    for (size_t s = 0; s + F + endCut < y.size(); s += F) {
        bool ok = true;
        for (size_t i = s; i < s + F && ok; i += 32) ok = mask[i] != 0;
        if (! ok) continue;
        double a = 0, b = 0;
        for (size_t i = s; i < s + F; ++i) { a += (double) y[i] * y[i]; b += (double) ref[i] * ref[i]; }
        if (b > 0) d.push_back(10 * std::log10((a + 1e-30) / b));
    }
    if (d.empty()) return 0;
    std::sort(d.begin(), d.end());
    return d[d.size() / 2];
}

// Goertzel power (sine power, dB) of a frequency over masked samples
static double tonePowerDb(const std::vector<float>& x, double f, double sr, const std::vector<uint8_t>& mask, size_t endCut) {
    // accumulate over 0.25 s windows fully inside the mask
    const size_t W = (size_t) (0.25 * sr);
    double acc = 0; int cnt = 0;
    const double c = 2 * std::cos(2 * M_PI * f / sr);
    for (size_t s = 0; s + W + endCut < x.size(); s += W / 2) {
        bool ok = true;
        for (size_t i = s; i < s + W && ok; i += 64) ok = mask[i] != 0;
        if (! ok) continue;
        double s1 = 0, s2 = 0, ws = 0;
        for (size_t i = 0; i < W; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / W);
            ws += w;
            const double v = x[s + i] * w + c * s1 - s2;
            s2 = s1; s1 = v;
        }
        acc += 2 * (s1 * s1 + s2 * s2 - c * s1 * s2) / (ws * ws);
        ++cnt;
    }
    return cnt ? tu::powToDb(acc / cnt) : -300;
}

// "Musical noise" detector: share of time-frequency cells in the silences that stick out
// more than 10x above that bin's median. Steady noise gives ~0.1 %; musical noise much more.
static double isolatedPeakRate(const std::vector<float>& x, const std::vector<uint8_t>& mask, size_t endCut) {
    const int N = 1024;
    RealFft fft; fft.init(N);
    std::vector<float> fr(N);
    std::vector<cpx> X(N / 2 + 1);
    std::vector<std::vector<float>> frames;
    for (size_t s = 0; s + N + endCut < x.size(); s += N / 2) {
        bool ok = true;
        for (size_t i = s; i < s + N && ok; i += 32) ok = mask[i] != 0;
        if (! ok) continue;
        for (int i = 0; i < N; ++i) fr[i] = x[s + i] * (float) (0.5 - 0.5 * std::cos(2 * M_PI * i / N));
        fft.forward(fr.data(), X.data());
        std::vector<float> p(N / 2 + 1);
        for (int k = 0; k <= N / 2; ++k) p[k] = norm2(X[k]);
        frames.push_back(p);
    }
    if (frames.size() < 10) return 0;
    size_t cells = 0, peaks = 0;
    for (int k = 4; k < N / 2 - 4; ++k) {
        std::vector<float> col;
        for (auto& f : frames) col.push_back(f[k]);
        std::nth_element(col.begin(), col.begin() + col.size() / 2, col.end());
        const float med = col[col.size() / 2];
        for (auto& f : frames) { ++cells; if (f[k] > 10 * med) ++peaks; }
    }
    return 100.0 * peaks / cells;
}

// largest second-difference spike relative to the local RMS of the second difference
static double clickScore(const std::vector<float>& x) {
    double worst = 0;
    const size_t W = 512;
    std::vector<double> d2(x.size(), 0.0);
    for (size_t i = 1; i + 1 < x.size(); ++i) d2[i] = std::fabs((double) x[i + 1] - 2.0 * x[i] + x[i - 1]);
    for (size_t s = W; s + W < x.size(); s += W) {
        double e = 0, mx = 0;
        for (size_t i = s - W; i < s + W; ++i) e += d2[i] * d2[i];
        const double rms = std::sqrt(e / (2 * W)) + 1e-7;
        for (size_t i = s; i < s + W; ++i) mx = std::max(mx, d2[i]);
        worst = std::max(worst, mx / rms);
    }
    return worst;
}

static std::vector<Phrase> phrasesFor(double seconds, double startMidi = 57) {
    std::vector<Phrase> ph;
    double t = 1.2;
    int i = 0;
    while (t < seconds - 2.0) {
        const double len = 1.8 + 0.6 * ((i * 7) % 3);
        ph.push_back({ t, std::min(len, seconds - 1.0 - t), startMidi + ((i * 5) % 4) });
        t += len + 0.9 + 0.3 * (i % 2);
        ++i;
    }
    return ph;
}

struct Session {
    double sr = 44100;
    std::vector<float> lead, mix;
    std::vector<uint8_t> voiced;
    Chans side;
};

static Session makeSession(double sr, double seconds, unsigned seed = 7) {
    Session s;
    s.sr = sr;
    s.lead = tu::singPhrases(sr, seconds, phrasesFor(seconds), s.voiced, seed, -20.0);
    s.mix = s.lead;
    return s;
}

static void add(std::vector<float>& a, const std::vector<float>& b, float g = 1.0f) {
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) a[i] += g * b[i];
}

int main(int argc, char** argv) {
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
    _mm_setcsr(_mm_getcsr() | 0x8040);   // flush denormals to zero, like the plugin
#endif
    const std::string outDir = argc > 1 ? argv[1] : ".";
    const char* voicePath = argc > 2 ? argv[2] : nullptr;

    // ------------------------------------------------------------------ FFT
    std::printf("[fft]\n");
    {
        for (int N : { 16, 64, 1024 }) {
            RealFft f; f.init(N);
            std::vector<float> x(N), y(N);
            std::mt19937 rng(N);
            std::normal_distribution<float> nd(0, 1);
            for (float& v : x) v = nd(rng);
            std::vector<cpx> X(N / 2 + 1);
            f.forward(x.data(), X.data());
            double err = 0, ref = 0;
            for (int k = 0; k <= N / 2; ++k) {
                std::complex<double> s = 0;
                for (int n = 0; n < N; ++n) s += (double) x[n] * std::polar(1.0, -2 * M_PI * k * n / N);
                err += std::norm(s - std::complex<double>(X[k].real(), X[k].imag()));
                ref += std::norm(s);
            }
            f.inverse(X.data(), y.data());
            double rt = 0;
            for (int n = 0; n < N; ++n) rt = std::max(rt, (double) std::fabs(y[n] - x[n]));
            CHECK(10 * std::log10(err / ref) < -120 && rt < 1e-5, "FFT %d: error %.0f dB vs DFT, round trip %.1e", N,
                  10 * std::log10(err / ref + 1e-300), rt);
        }
    }

    // ------------------------------------------------------------------ transparency / latency
    std::printf("[transparency]\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 }) {
        Engine e; e.prepare(sr, 2);
        const size_t n = (size_t) (sr * 2);
        Chans in = { tu::whiteNoise(n, -20, 1), tu::whiteNoise(n, -20, 2) };
        Chans out = run(e, Params(), in, nullptr, 480);
        const int L = e.latencySamples();
        double mx = 0;
        for (int c = 0; c < 2; ++c)
            for (size_t i = (size_t) L; i < n; ++i) mx = std::max(mx, (double) std::fabs(out[c][i] - in[c][i - L]));
        CHECK(mx < 2e-5, "%.0f Hz: all off = input delayed by exactly %d samples (%.1f ms), max error %.1e",
              sr, L, 1000.0 * L / sr, mx);
        Engine e2; e2.prepare(sr, 2);
        Params p; p.listenRemoved = true;
        Chans d = run(e2, p, in, nullptr, 480);
        double md = 0;
        for (int c = 0; c < 2; ++c) for (size_t i = (size_t) (0.05 * sr); i < n; ++i) md = std::max(md, (double) std::fabs(d[c][i]));
        CHECK(md < 2e-5, "%.0f Hz: 'listen to what is removed' with nothing on is silent (max %.1e)", sr, md);
    }

    // ------------------------------------------------------------------ noise estimator calibration
    std::printf("[noise estimate]\n");
    {
        const double sr = 44100;
        for (int kind = 0; kind < 2; ++kind) {
            Engine e; e.prepare(sr, 1);
            const size_t n = (size_t) (sr * 12);
            Chans in = { kind == 0 ? tu::whiteNoise(n, -50, 5) : tu::pinkNoise(n, -50, 5) };
            run(e, Params(), in, nullptr, 512);
            // compare the estimate with the true mean periodogram (sqrt-Hann frames)
            const int N = e.fftSize(), K = N / 2 + 1;
            RealFft f; f.init(N);
            std::vector<float> fr(N);
            std::vector<cpx> X(K);
            std::vector<double> mean(K, 0.0);
            int cnt = 0;
            for (size_t s = n / 2; s + N < n; s += N / 2, ++cnt) {
                for (int i = 0; i < N; ++i) fr[i] = in[0][s + i] * (float) std::sqrt(0.5 - 0.5 * std::cos(2 * M_PI * i / N));
                f.forward(fr.data(), X.data());
                for (int k = 0; k < K; ++k) mean[k] += norm2(X[k]);
            }
            std::vector<double> ratio;
            const float* lam = e.noiseEstimate();
            for (int k = 8; k < K - 8; ++k) ratio.push_back(10 * std::log10(lam[k] / (mean[k] / cnt)));
            std::sort(ratio.begin(), ratio.end());
            const double med = ratio[ratio.size() / 2];
            CHECK(std::fabs(med) < 1.5, "%s noise: estimate within %.2f dB of the true level (spread %.2f..%.2f dB)",
                  kind == 0 ? "white" : "pink", med, ratio[ratio.size() / 10], ratio[ratio.size() * 9 / 10]);
        }
    }

    const double sr = 44100;
    const double secs = 24;

    // ------------------------------------------------------------------ air / hiss
    std::printf("[air / hiss]\n");
    {
        Session s = makeSession(sr, secs);
        const size_t n = s.mix.size();
        std::vector<float> noise = tu::whiteNoise(n, -60, 11);
        add(noise, tu::pinkNoise(n, -58, 12));
        add(s.mix, noise);
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, nullptr); showStats("hiss", r);
        CHECK(r.valid && r.noiseFound, "analysis finds the air/hiss (%.1f dBFS, lead %.1f dBFS)", r.noiseDb, r.leadDb);
        CHECK(! r.humFound && ! r.bleedFound && ! r.rumbleFound, "and nothing else (hum %d, bleed %d, rumble %d)",
              r.humFound, r.bleedFound, r.rumbleFound);
        const int L = e.latencySamples();
        const auto gap = inside(s.voiced, sr, false, 0.25, 2.0);
        const auto voi = inside(s.voiced, sr, true, 0.1, 2.0);
        for (float amount : { 12.0f, 24.0f }) {
            Params p; p.noiseOn = true; p.noiseDb = amount;
            Chans out = run(e, p, in, nullptr, 512);
            e.reset();
            const auto y = aligned(out[0], L);
            const double red = rmsDb(in[0], gap, (size_t) L) - rmsDb(y, gap, (size_t) L);
            const double lvl = frameLevelChange(y, s.lead, voi, (size_t) L);
            const double snrIn = -diffDb(s.mix, s.lead, voi, (size_t) L), snrOut = -diffDb(y, s.lead, voi, (size_t) L);
            const double mnIn = isolatedPeakRate(in[0], gap, (size_t) L), mnOut = isolatedPeakRate(y, gap, (size_t) L);
            std::printf("  amount %.0f dB: silences -%.1f dB, voice level %+.2f dB, SNR in phrases %.1f -> %.1f dB, peaks %.2f%% -> %.2f%%\n",
                        amount, red, lvl, snrIn, snrOut, mnIn, mnOut);
            CHECK(red > amount - 2.5 && red < amount + 1.5, "amount %.0f dB: hiss in the silences down by %.1f dB", amount, red);
            CHECK(std::fabs(lvl) < 0.5, "amount %.0f dB: voice level unchanged (%+.2f dB)", amount, lvl);
            CHECK(snrOut > snrIn + 2.0, "amount %.0f dB: cleaner inside the phrases too (%.1f -> %.1f dB)", amount, snrIn, snrOut);
            CHECK(mnOut < std::max(0.6, 3 * mnIn), "amount %.0f dB: no musical noise (%.2f%% isolated peaks, input %.2f%%)", amount, mnOut, mnIn);
            if (amount == 12.0f) {
                tu::writeWav(outDir + "/hiss_in.wav", { in[0] }, (int) sr);
                tu::writeWav(outDir + "/hiss_out.wav", { y }, (int) sr);
            }
        }
    }

    // ------------------------------------------------------------------ mains hum
    std::printf("[hum]\n");
    for (double mains : { 50.0, 60.0 }) {
        Session s = makeSession(sr, secs, 21);
        const size_t n = s.mix.size();
        const double amps[5] = { -52, -44, -50, -56, -60 };
        for (size_t i = 0; i < n; ++i) {
            double v = 0;
            for (int h = 0; h < 5; ++h) v += tu::dbToAmp(amps[h] + 3) * std::sin(2 * M_PI * mains * (h + 1) * i / sr + h);
            s.mix[i] += (float) v;
        }
        add(s.mix, tu::whiteNoise(n, -78, 4));
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, nullptr); showStats("hum", r);
        CHECK(r.humFound && r.humHz == (float) mains, "%.0f Hz hum found: %.0f Hz, %.1f dB above its surroundings",
              mains, r.humHz, r.humAboveDb);
        Params p; p.humOn = true;
        Chans out = run(e, p, in, nullptr, 512);
        const int L = e.latencySamples();
        const auto y = aligned(out[0], L);
        const auto gap = inside(s.voiced, sr, false, 0.25, 2.0);
        const auto voi = inside(s.voiced, sr, true, 0.1, 2.0);
        double worst = 1e9;
        for (int h = 1; h <= 3; ++h)
            worst = std::min(worst, tonePowerDb(in[0], mains * h, sr, gap, (size_t) L) - tonePowerDb(y, mains * h, sr, gap, (size_t) L));
        CHECK(worst > 30, "%.0f Hz hum: harmonics 1-3 down by at least %.1f dB", mains, worst);
        const double lvl = frameLevelChange(y, s.lead, voi, (size_t) L);
        CHECK(std::fabs(lvl) < 0.2, "%.0f Hz hum: voice level unchanged (%+.2f dB)", mains, lvl);
    }

    // ------------------------------------------------------------------ rumble
    std::printf("[rumble]\n");
    {
        Session s = makeSession(sr, secs, 31);
        const size_t n = s.mix.size();
        std::vector<float> rum = tu::whiteNoise(n, -20, 8);
        tu::Biquad lp1, lp2; lp1.set(tu::Biquad::LowPass, 35, 0.7, 0, sr); lp2.set(tu::Biquad::LowPass, 35, 0.7, 0, sr);
        for (float& v : rum) v = lp2.process(lp1.process(v));
        double e2 = 0; for (float v : rum) e2 += (double) v * v;
        const float g = (float) (tu::dbToAmp(-50) / std::sqrt(e2 / n));
        add(s.mix, rum, g);
        add(s.mix, tu::whiteNoise(n, -80, 9));
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, nullptr); showStats("rumble", r);
        CHECK(r.rumbleFound, "rumble found (%.1f dBFS below 60 Hz)", r.rumbleDb);
        Params p; p.rumbleOn = true; p.rumbleHz = 70;
        Chans out = run(e, p, in, nullptr, 512);
        const int L = e.latencySamples();
        const auto y = aligned(out[0], L);
        const auto gap = inside(s.voiced, sr, false, 0.25, 2.0);
        const auto voi = inside(s.voiced, sr, true, 0.1, 2.0);
        const double red = tonePowerDb(in[0], 30, sr, gap, (size_t) L) - tonePowerDb(y, 30, sr, gap, (size_t) L);
        CHECK(red > 20, "rumble at 30 Hz down by %.1f dB", red);
        const double lvl = frameLevelChange(y, s.lead, voi, (size_t) L);
        CHECK(std::fabs(lvl) < 0.3, "voice level unchanged (%+.2f dB)", lvl);
    }

    // ------------------------------------------------------------------ headphone bleed
    std::printf("[headphone bleed]\n");
    for (int variant = 0; variant < 2; ++variant) {   // 0: bleed arrives late, 1: arrives 2 ms early
        Session s = makeSession(sr, secs, 41);
        const size_t n = s.mix.size();
        Chans side(2);
        tu::beat(sr, n, side[0], side[1]);
        // leak path: headphone shell (high-passed), a few ms of air, a room reflection
        std::vector<float> mono(n), bleed(n, 0.0f);
        for (size_t i = 0; i < n; ++i) mono[i] = 0.5f * (side[0][i] + side[1][i]);
        tu::Biquad hp, pk; hp.set(tu::Biquad::HighPass, 400, 0.6, 0, sr); pk.set(tu::Biquad::Peak, 3000, 1.0, 6, sr);
        std::vector<float> shell(n);
        for (size_t i = 0; i < n; ++i) shell[i] = pk.process(hp.process(mono[i]));
        const int d1 = variant == 0 ? (int) (0.0023 * sr) : -(int) (0.002 * sr);
        const int d2 = d1 + (int) (0.011 * sr);
        for (size_t i = 0; i < n; ++i) {
            const long a = (long) i - d1, b = (long) i - d2;
            float v = 0;
            if (a >= 0 && a < (long) n) v += (float) tu::dbToAmp(-30) * shell[(size_t) a];
            if (b >= 0 && b < (long) n) v += (float) tu::dbToAmp(-40) * shell[(size_t) b];
            bleed[i] = v;
        }
        add(s.mix, bleed);
        add(s.mix, tu::whiteNoise(n, -80, 13));
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, &side); showStats("bleed+sc", r);
        const auto gap = inside(s.voiced, sr, false, 0.25, 4.0);
        const auto voi = inside(s.voiced, sr, true, 0.1, 4.0);
        CHECK(r.sidechain && r.bleedFound, "%s bleed found with the side-chain: %.1f dBFS (lead %.1f), already %.1f dB cancelled",
              variant ? "early" : "late", r.bleedDb, r.leadDb, r.bleedCancelDb);
        Params p; p.bleedOn = true; p.bleedDb = 12;
        double cpuSec = 0;
        Chans out = run(e, p, in, &side, 512, &cpuSec);
        const int L = e.latencySamples();
        const auto y = aligned(out[0], L);
        const double gapRed = rmsDb(in[0], gap, (size_t) L) - rmsDb(y, gap, (size_t) L);
        std::vector<float> bleedOnly(n), resid(n);
        const double bleedInPhrases = rmsDb(bleed, voi, (size_t) L);
        for (size_t i = 0; i < n; ++i) resid[i] = y[i] - s.lead[i];
        const double residInPhrases = rmsDb(resid, voi, (size_t) L);
        const double lvl = frameLevelChange(y, s.lead, voi, (size_t) L);
        CHECK(gapRed > 22, "%s bleed: instrumental between phrases down by %.1f dB", variant ? "early" : "late", gapRed);
        CHECK(bleedInPhrases - residInPhrases > 12, "%s bleed: under the voice down by %.1f dB (what is left: %.1f dBFS)",
              variant ? "early" : "late", bleedInPhrases - residInPhrases, residInPhrases);
        CHECK(std::fabs(lvl) < 0.3, "%s bleed: voice level unchanged (%+.2f dB)", variant ? "early" : "late", lvl);
        std::printf("  canceller: converged %d, residual %.1f dB, %.1f%% of real time (mono)\n", e.bleedConverged(0), 10 * std::log10(e.bleedResidual() + 1e-30),
                    100.0 * cpuSec / secs);
        if (variant == 0) {
            tu::writeWav(outDir + "/bleed_in.wav", { in[0] }, (int) sr);
            tu::writeWav(outDir + "/bleed_out.wav", { y }, (int) sr);
        }
        // without the side-chain the analysis can only suspect it
        Engine e2; e2.prepare(sr, 1);
        const Report r2 = analyse(e2, in, nullptr); showStats("bleed no sc", r2);
        if (variant == 0)
            CHECK(! r2.sidechain && r2.bleedFound && ! r2.ambienceFound && ! r2.noiseFound,
                  "without the side-chain: music suspected in the silences (top end moving %.1f dB, midrange %.1f dB), not taken for air or voices",
                  r2.hfFlux, r2.midFlux);
    }

    // ------------------------------------------------------------------ voices around (gate)
    std::printf("[voices around]\n");
    {
        Session s = makeSession(sr, secs, 51);
        const size_t n = s.mix.size();
        // someone talking nearby: a lower voice, other formants, syllabic bursts, reverberant
        std::vector<uint8_t> v2;
        std::vector<Phrase> talk;
        for (double t = 0.3; t < secs - 1; t += 0.33) talk.push_back({ t, 0.2, 48 + std::fmod(t * 7, 5) });
        std::vector<float> talker = tu::singPhrases(sr, secs, talk, v2, 77, -20.0, 0.85);
        std::vector<float> rev(n, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            rev[i] = talker[i];
            for (int tap = 1; tap <= 6; ++tap) {
                const size_t d = (size_t) (tap * 0.017 * sr);
                if (i >= d) rev[i] += (float) std::pow(0.55, tap) * talker[i - d];
            }
        }
        double e2 = 0; for (float v : rev) e2 += (double) v * v;
        add(s.mix, rev, (float) (tu::dbToAmp(-50) / std::sqrt(e2 / n)));
        add(s.mix, tu::whiteNoise(n, -78, 14));
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, nullptr); showStats("voices", r);
        CHECK(r.ambienceFound, "voices around found in %.0f%% of the silences (%.1f dBFS, lead %.1f)", r.ambiencePercent,
              r.ambienceDb, r.leadDb);
        Params p; p.gateOn = true; p.gateDb = 18;
        Chans out = run(e, p, in, nullptr, 512);
        const int L = e.latencySamples();
        const auto y = aligned(out[0], L);
        const auto gap = inside(s.voiced, sr, false, 0.35, 2.0);
        const auto voi = inside(s.voiced, sr, true, 0.1, 2.0);
        const double red = rmsDb(in[0], gap, (size_t) L) - rmsDb(y, gap, (size_t) L);
        const double lvl = frameLevelChange(y, s.lead, voi, (size_t) L);
        CHECK(red > 15, "talking between the phrases down by %.1f dB", red);
        CHECK(std::fabs(lvl) < 0.2, "voice level unchanged (%+.2f dB)", lvl);
        // onsets: the first 40 ms of every phrase (with its consonant) must come through whole
        double worst = 0;
        for (const Phrase& ph : phrasesFor(secs)) {
            if (ph.start < 2.0) continue;
            const size_t a = (size_t) (ph.start * sr), b = a + (size_t) (0.04 * sr);
            double ei = 0, eo = 0;
            for (size_t i = a; i < b; ++i) { ei += (double) s.lead[i] * s.lead[i]; eo += (double) y[i] * y[i]; }
            worst = std::min(worst, 10 * std::log10(eo / ei));
        }
        CHECK(worst > -1.0, "phrase starts untouched (worst %.2f dB)", worst);
        tu::writeWav(outDir + "/voices_in.wav", { in[0] }, (int) sr);
        tu::writeWav(outDir + "/voices_out.wav", { y }, (int) sr);
    }

    // ------------------------------------------------------------------ everything at once
    std::printf("[full session]\n");
    {
        Session s = makeSession(sr, 60, 61);
        const size_t n = s.mix.size();
        Chans side(2);
        tu::beat(sr, n, side[0], side[1]);
        for (size_t i = 0; i < n; ++i) {
            s.mix[i] += (float) (tu::dbToAmp(-34) * 0.5 * (side[0][i > 100 ? i - 100 : 0] + side[1][i > 100 ? i - 100 : 0]));
            s.mix[i] += (float) (tu::dbToAmp(-50) * std::sin(2 * M_PI * 100 * i / sr));
        }
        add(s.mix, tu::pinkNoise(n, -62, 15));
        Chans in = { s.mix, s.mix };
        Engine e; e.prepare(sr, 2);
        const Report r = analyse(e, in, &side); showStats("full", r);
        std::printf("  report: noise %d (%.1f), hum %d (%.0f Hz), rumble %d, bleed %d (%.1f), ambience %d (%.0f%%), gate %.1f dB\n",
                    r.noiseFound, r.noiseDb, r.humFound, r.humHz, r.rumbleFound, r.bleedFound, r.bleedDb, r.ambienceFound,
                    r.ambiencePercent, r.gateThresholdDb);
        Params p;
        p.noiseOn = p.humOn = p.rumbleOn = p.bleedOn = p.gateOn = true;
        double t = 0;
        Chans out = run(e, p, in, &side, 512, &t);
        double worst = 0;
        bool finite = true;
        for (auto& c : out) for (float v : c) finite = finite && std::isfinite(v);
        const double pct = 100.0 * t / 60.0;
        CHECK(finite, "output finite");
        CHECK(pct < (onCI ? 25.0 : 8.0), "everything on, stereo + side-chain: %.1f%% of one core in real time", pct);
        // identical result whatever the host block size
        Engine e2; e2.prepare(sr, 2);
        e2.setLearned(e.getLearned());
        e.reset();
        Chans a = run(e, p, in, &side, 512);
        Chans b = run(e2, p, in, &side, 0);   // random block sizes
        for (int c = 0; c < 2; ++c) for (size_t i = 0; i < n; ++i) worst = std::max(worst, (double) std::fabs(a[c][i] - b[c][i]));
        (void) worst;
        // e and e2 differ in their adaptive history (e has played the session before), so
        // compare two fresh engines instead
        Engine e3, e4; e3.prepare(sr, 2); e4.prepare(sr, 2);
        e3.setLearned(e.getLearned()); e4.setLearned(e.getLearned());
        Chans c3 = run(e3, p, in, &side, 512), c4 = run(e4, p, in, &side, 0);
        double md = 0;
        for (int c = 0; c < 2; ++c) for (size_t i = 0; i < n; ++i) md = std::max(md, (double) std::fabs(c3[c][i] - c4[c][i]));
        CHECK(md == 0.0, "same output with any host block size (max difference %.1e)", md);
        // listen to what is removed: output + removed = input
        Engine e5; e5.prepare(sr, 2); e5.setLearned(e.getLearned());
        Params pr = p; pr.listenRemoved = true;
        Chans rem = run(e5, pr, in, &side, 512);
        const int L = e.latencySamples();
        double mx = 0;
        for (size_t i = (size_t) L; i < n; ++i) mx = std::max(mx, (double) std::fabs(rem[0][i] + c3[0][i] - in[0][i - L]));
        CHECK(mx < 1e-4, "'listen to what is removed' + output = input (max error %.1e)", mx);
        tu::writeWav(outDir + "/full_in.wav", { in[0] }, (int) sr);
        tu::writeWav(outDir + "/full_out.wav", { aligned(c3[0], L) }, (int) sr);
    }

    // ------------------------------------------------------------------ switching while playing
    std::printf("[switching]\n");
    {
        Session s = makeSession(sr, 20, 71);
        const size_t n = s.mix.size();
        add(s.mix, tu::pinkNoise(n, -55, 16));
        for (size_t i = 0; i < n; ++i) s.mix[i] += (float) (tu::dbToAmp(-45) * std::sin(2 * M_PI * 50 * i / sr));
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        analyse(e, in, nullptr);
        Params p;
        auto toggler = [&](size_t pos, Params& q) {
            const int step = (int) (pos / (size_t) (0.37 * sr));
            q.noiseOn = step % 2; q.gateOn = (step / 2) % 2; q.humOn = (step / 3) % 2; q.rumbleOn = (step / 5) % 2;
            q.listenRemoved = step % 7 == 3; q.outputDb = (step % 4) * 2.0f - 3.0f;
            q.noiseDb = 6.0f + (float) (step % 5) * 5.0f;
        };
        Chans out = run(e, p, in, nullptr, 256, nullptr, toggler);
        const double ci = clickScore(in[0]), co = clickScore(out[0]);
        CHECK(co < std::max(ci * 1.5, 40.0), "no clicks when switching every 0.37 s (score %.1f, input %.1f)", co, ci);
        bool finite = true;
        for (float v : out[0]) finite = finite && std::isfinite(v);
        CHECK(finite, "output finite");
    }

    // ------------------------------------------------------------------ bad input
    std::printf("[robustness]\n");
    {
        Engine e; e.prepare(sr, 2);
        const size_t n = (size_t) (sr * 3);
        Chans in = { tu::whiteNoise(n, -20, 1), tu::whiteNoise(n, -20, 2) };
        for (size_t i = 1000; i < n; i += 4001) { in[0][i] = NAN; in[1][i] = INFINITY; }
        for (size_t i = 50000; i < 52000; ++i) in[0][i] = 1.0e5f;
        Chans side = { tu::whiteNoise(n, -10, 3) };
        side[0][777] = NAN;
        Params p; p.noiseOn = p.humOn = p.rumbleOn = p.bleedOn = p.gateOn = true;
        Chans out = run(e, p, in, &side, 333);
        bool finite = true;
        for (auto& c : out) for (float v : c) finite = finite && std::isfinite(v);
        size_t tail = 0;
        for (size_t i = n - 4000; i < n; ++i) tail += std::fabs(out[0][i]) < 1.0f ? 1 : 0;
        CHECK(finite && tail == 4000, "NaN / infinity / huge samples do not break the output");
    }

    // ------------------------------------------------------------------ 1.1: modes and latency
    std::printf("[modes]\n");
    {
        Engine e; e.prepare(sr, 2);
        const int mix = e.latencyFor(0), direct = e.latencyFor(1);
        CHECK(direct < (int) (0.05 * sr) && mix - direct >= (int) (1.2 * sr) && mix - direct < (int) (1.25 * sr),
              "latency: Direct %.1f ms, Mixage %.2f s (1.2 s of look-ahead)", 1000.0 * direct / sr, mix / sr);
        const size_t n = (size_t) (sr * 3);
        Chans in = { tu::whiteNoise(n, -20, 1), tu::whiteNoise(n, -20, 2) };
        Params p; p.lookMode = 1;
        Chans out = run(e, p, in, nullptr, 480);
        const int L = e.latencySamples();
        double mx = 0;
        for (int c = 0; c < 2; ++c)
            for (size_t i = (size_t) L; i < n; ++i) mx = std::max(mx, (double) std::fabs(out[c][i] - in[c][i - L]));
        CHECK(L == direct && mx < 2e-5, "Direct mode, all off = input delayed by exactly %d samples (max error %.1e)", L, mx);
    }

    // ------------------------------------------------------------------ 1.1: the recogniser
    std::printf("[recogniser]\n");
    std::shared_ptr<const YamnetModel> model;
#ifdef DMD_MODEL_FILE
    model = loadYamnetModelFile(DMD_MODEL_FILE);
#endif
    CHECK(model != nullptr, "sound recogniser weights load (3.8 MB, 521 classes)");
    // a phone ringing (440 + 480 Hz, 1 s on, 0.5 s off) and a wailing siren (650-1300 Hz)
    auto ring = [](double rate, size_t n, double levelDb, double phase0) {
        std::vector<float> y(n);
        const double a = tu::dbToAmp(levelDb) / std::sqrt(0.5 + 0.5);
        for (size_t i = 0; i < n; ++i) {
            const double t = (double) i / rate;
            const double on = std::fmod(t + phase0, 1.5) < 1.0 ? 1.0 : 0.0;
            y[i] = (float) (a * on * (std::sin(2 * M_PI * 440 * t) + std::sin(2 * M_PI * 480 * t)));
        }
        return y;
    };
    if (model) {
        auto groups = [&](const std::vector<float>& x, double rate, std::vector<std::array<float, kNumCategories>>& cats) {
            LogMelFrontEnd fe; fe.prepare(rate);
            YamnetRunner net(model);
            std::vector<float> frames, scores(kYamnetClasses);
            for (size_t pos = 0; pos < x.size(); pos += 512) {
                const int f = fe.push(x.data() + pos, (int) std::min<size_t>(512, x.size() - pos));
                for (int i = 0; i < f; ++i) frames.insert(frames.end(), fe.frame(i), fe.frame(i) + kMelBands);
            }
            const int total = (int) (frames.size() / kMelBands);
            for (int s = 0; s + kPatchFrames <= total; s += kPatchHop) {
                net.run(&frames[(size_t) s * kMelBands], scores.data());
                std::array<float, kNumCategories> c {}; float voice = 0;
                SoundScene::categoryScores(scores.data(), c.data(), voice);
                cats.push_back(c);
            }
        };
        const int phones = categoryIndex("phones"), sirens = categoryIndex("sirens");
        for (double rate : { 44100.0, 48000.0 }) {
            std::vector<std::array<float, kNumCategories>> cats;
            groups(ring(rate, (size_t) (4 * rate), -20, 0.0), rate, cats);
            float worst = 1;
            for (auto& c : cats) worst = std::min(worst, c[(size_t) phones]);
            CHECK(! cats.empty() && worst > 0.8f, "%.0f Hz: a phone ringing is heard as 'phones' in every patch (lowest %.2f)", rate, worst);
        }
        {
            const size_t n = (size_t) (4 * sr);
            std::vector<float> y(n);
            double ph = 0;
            for (size_t i = 0; i < n; ++i) {
                ph += 2 * M_PI * (975 + 325 * std::sin(2 * M_PI * (double) i / sr / 1.6)) / sr;
                y[i] = (float) (0.3 * std::sin(ph) + 0.12 * std::sin(2 * ph) + 0.06 * std::sin(3 * ph));
            }
            std::vector<std::array<float, kNumCategories>> cats;
            groups(y, sr, cats);
            int hits = 0;
            for (auto& c : cats) hits += c[(size_t) sirens] >= kCategories[sirens].threshold ? 1 : 0;
            CHECK(hits * 10 >= (int) cats.size() * 6, "a wailing siren is heard as 'sirens' in %d of %d patches", hits, (int) cats.size());
        }
        {
            std::vector<std::array<float, kNumCategories>> cats;
            groups(tu::whiteNoise((size_t) (3 * sr), -80, 4), sr, cats);
            int any = 0;
            for (auto& c : cats) for (int k = 0; k < kNumCategories; ++k) any += c[(size_t) k] >= kCategories[k].threshold ? 1 : 0;
            CHECK(any == 0, "near silence: no sound group heard (%d)", any);
        }
    }

    // ------------------------------------------------------------------ 1.1: sounds ticked / kept
    std::printf("[sounds between the phrases]\n");
    if (model) {
        // long gaps: a phone ringing as loud as the singer, at least 1 s from every phrase
        const double secs = 30;
        std::vector<Phrase> ph;
        for (double t = 1.0; t + 2.5 < secs; t += 5.0) ph.push_back({ t, 2.5, 57.0 + std::fmod(t, 4.0) });
        std::vector<uint8_t> voiced;
        const std::vector<float> lead = tu::singPhrases(sr, secs, ph, voiced, 81, -20.0);
        const size_t n = lead.size();
        std::vector<float> rings(n, 0.0f);
        std::vector<uint8_t> ringMask(n, 0);
        for (const Phrase& q : ph) {
            const size_t a = (size_t) ((q.start + q.length + 1.0) * sr), b = a + (size_t) (0.5 * sr);
            if (b + (size_t) (1.0 * sr) >= n) break;
            const auto r = ring(sr, b - a, -20, 0.0);
            for (size_t i = a; i < b; ++i) { rings[i] = r[i - a]; ringMask[i] = 1; }
        }
        std::vector<float> mix = lead;
        add(mix, rings);
        add(mix, tu::pinkNoise(n, -70, 33));
        Chans in = { mix };
        auto render = [&](unsigned int mask, int lookMode, int block, std::vector<float>& y) {
            Engine e; e.setModel(model); e.prepare(sr, 1);
            Params p; p.gateOn = true; p.gateDb = 24; p.removeMask = mask; p.lookMode = lookMode; p.offline = true;
            Chans out = run(e, p, in, nullptr, block);
            y = aligned(out[0], e.latencySamples());
            return e.getScene();
        };
        std::vector<float> y, yRandom, yKept, yDirect;
        const SceneReport sc = render(defaultRemoveMask(), 0, 512, y);
        const int phones = categoryIndex("phones");
        CHECK(sc.model && sc.heard(phones), "the phone is listed (heard %.1f s, best score %.2f)", sc.count[phones] * kPatchHopSeconds,
              sc.best[phones]);
        const auto voi = inside(voiced, sr, true, 0.05, 0.0);
        const size_t cut = (size_t) (2 * sr);
        const double red = rmsDb(in[0], ringMask, cut) - rmsDb(y, ringMask, cut);
        const double lvl = frameLevelChange(y, lead, voi, cut);
        double worstVoice = 0;   // every 20 ms of the phrases
        for (size_t s = 0; s + 882 + cut < n; s += 882) {
            bool ok = true;
            for (size_t i = s; i < s + 882 && ok; i += 21) ok = voi[i] != 0;
            if (! ok) continue;
            double a = 0, b = 0;
            for (size_t i = s; i < s + 882; ++i) { a += (double) y[i] * y[i]; b += (double) mix[i] * mix[i]; }
            worstVoice = std::min(worstVoice, 10 * std::log10((a + 1e-30) / (b + 1e-30)));
        }
        CHECK(red > 18, "ticked: the phone, as loud as the singer, down by %.1f dB", red);
        CHECK(std::fabs(lvl) < 0.2 && worstVoice > -1.0, "ticked: the phrases untouched (median %+.2f dB, worst 20 ms %+.2f dB)", lvl,
              worstVoice);
        render(defaultRemoveMask() & ~(1u << phones), 0, 512, yKept);
        const double redKept = rmsDb(in[0], ringMask, cut) - rmsDb(yKept, ringMask, cut);
        CHECK(redKept < 6.5, "unticked: the phone is kept (down by %.1f dB only)", redKept);
        render(defaultRemoveMask(), 0, 0, yRandom);
        double md = 0;
        for (size_t i = 0; i < n; ++i) md = std::max(md, (double) std::fabs(y[i] - yRandom[i]));
        CHECK(md == 0.0, "offline render with the recogniser: same output with any host block size (max difference %.1e)", md);
        render(defaultRemoveMask(), 1, 512, yDirect);
        const double redDirect = rmsDb(in[0], ringMask, cut) - rmsDb(yDirect, ringMask, cut);
        CHECK(redDirect < 3.0, "Direct mode: no decision without the look-ahead (the phone down by %.1f dB)", redDirect);
        tu::writeWav(outDir + "/sounds_in.wav", { in[0] }, (int) sr);
        tu::writeWav(outDir + "/sounds_out.wav", { y }, (int) sr);
    }

    // ------------------------------------------------------------------ 1.1: background under the voice
    std::printf("[background under the voice]\n");
    {
        Session s = makeSession(sr, 40, 91);
        const size_t n = s.mix.size();
        // people talking further away (several voices, reverberant), over a little room tone
        std::vector<float> bg = tu::pinkNoise(n, -66, 92);
        for (int who = 0; who < 3; ++who) {
            std::vector<uint8_t> v2;
            std::vector<Phrase> far;
            for (double t = 0.1 + 0.15 * who; t < 39; t += 0.42 + 0.05 * who) far.push_back({ t, 0.28, 47 + 4 * who + std::fmod(t * 5, 5) });
            std::vector<float> talk = tu::singPhrases(sr, 40, far, v2, 93 + (unsigned) who, -38.0, 0.85 + 0.1 * who);
            for (size_t i = 0; i < n; ++i) {
                float r = talk[i];
                for (int tap = 1; tap <= 5; ++tap) {
                    const size_t d = (size_t) ((0.013 + 0.004 * who) * tap * sr);
                    if (i >= d) r += (float) std::pow(0.6, tap) * talk[i - d];
                }
                bg[i] += r;
            }
        }
        add(s.mix, bg);
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, nullptr);
        CHECK(r.ambUnderFound, "background under the voice found (%.1f dB below the lead)", r.ambUnderDb);
        auto residual = [&](bool amb, std::vector<float>& y) {
            Engine e2; e2.prepare(sr, 1); e2.setLearned(e.getLearned());
            Params p; p.noiseOn = true; p.gateOn = true; p.ambOn = amb; p.ambDb = 10;
            Chans out = run(e2, p, in, nullptr, 512);
            y = aligned(out[0], e2.latencySamples());
        };
        std::vector<float> y0, y1;
        residual(false, y0);
        residual(true, y1);
        const auto voi = inside(s.voiced, sr, true, 0.1, 3.0);
        const size_t cut = (size_t) (2 * sr);
        std::vector<float> d0(n), d1(n);
        for (size_t i = 0; i < n; ++i) { d0[i] = y0[i] - s.lead[i]; d1[i] = y1[i] - s.lead[i]; }
        const double bgIn = rmsDb(bg, voi, cut), left0 = rmsDb(d0, voi, cut), left1 = rmsDb(d1, voi, cut);
        const double lvl = frameLevelChange(y1, s.lead, voi, cut);
        // voices further away have the same harmonics as the singer: only what lies between the
        // singer's harmonics can go without touching the voice
        CHECK(left1 < left0 - 0.5, "under the voice: background %.1f dBFS, left %.1f without / %.1f dBFS with the stage", bgIn, left0, left1);
        CHECK(std::fabs(lvl) < 0.3, "voice level unchanged (%+.2f dB)", lvl);
        const auto b0 = bandLevels(y0, sr, voi, cut), b1 = bandLevels(y1, sr, voi, cut);
        double worst = 0;
        for (size_t k = 1; k + 1 < b0.size(); ++k) worst = std::max(worst, std::fabs(b1[k] - b0[k]));
        CHECK(worst < 1.5, "voice bands within %.2f dB of the render without the stage", worst);
        tu::writeWav(outDir + "/background_in.wav", { in[0] }, (int) sr);
        tu::writeWav(outDir + "/background_out.wav", { y1 }, (int) sr);
    }

    // ------------------------------------------------------------------ 1.1: room echo
    std::printf("[room echo]\n");
    {
        Session s = makeSession(sr, 40, 101);
        const size_t n = s.mix.size();
        // a bare room: RT60 0.8 s, reflections from 20 ms on
        const double rt = 0.8;
        const size_t len = (size_t) (1.2 * sr), pre = (size_t) (0.02 * sr);
        std::vector<float> h(len, 0.0f);
        std::mt19937 rng(102);
        std::normal_distribution<float> nd(0, 1);
        double eh = 0;
        for (size_t i = pre; i < len; ++i) {
            h[i] = nd(rng) * (float) std::exp(-6.9078 * (double) i / sr / rt);
            eh += (double) h[i] * h[i];
        }
        // reverberation about 6 dB under the direct sound
        const float g = (float) (0.5 / std::sqrt(eh));
        std::vector<float> wet(n, 0.0f);
        {
            const int F = 1 << 18;
            RealFft fft; fft.init(F);
            std::vector<float> a(F), b(F), o(F);
            std::vector<cpx> A(F / 2 + 1), B(F / 2 + 1);
            std::fill(b.begin(), b.end(), 0.0f);
            for (size_t i = 0; i < len; ++i) b[i] = h[i] * g;
            fft.forward(b.data(), B.data());
            const size_t hop = (size_t) F - len;
            for (size_t s0 = 0; s0 < n; s0 += hop) {
                std::fill(a.begin(), a.end(), 0.0f);
                for (size_t i = 0; i < hop && s0 + i < n; ++i) a[i] = s.lead[s0 + i];
                fft.forward(a.data(), A.data());
                for (size_t k = 0; k < A.size(); ++k) A[k] *= B[k];
                fft.inverse(A.data(), o.data());
                for (size_t i = 0; i < (size_t) F && s0 + i < n; ++i) wet[s0 + i] += o[i];
            }
        }
        std::vector<float> mix = s.lead;
        add(mix, wet);
        add(mix, tu::whiteNoise(n, -80, 103));
        Chans in = { mix };
        Engine e; e.prepare(sr, 1);
        const Report r = analyse(e, in, nullptr);
        CHECK(r.reverbFound && r.rt60 > 0.4f && r.rt60 < 1.2f, "room echo found, decay %.2f s (room: %.2f s), echo %.0f%% of a held note", r.rt60, rt, 100.0 * e.getLearned().reverbShare);
        Params p; p.reverbOn = true; p.reverbDb = 6;
        Chans out = run(e, p, in, nullptr, 512);
        const auto y = aligned(out[0], e.latencySamples());
        // the tails: 80 to 500 ms after the end of each phrase
        std::vector<uint8_t> tail(n, 0);
        for (const Phrase& q : phrasesFor(40)) {
            const size_t a = (size_t) ((q.start + q.length + 0.08) * sr), b = (size_t) ((q.start + q.length + 0.5) * sr);
            for (size_t i = a; i < b && i < n; ++i) tail[i] = s.voiced[i] ? 0 : 1;
        }
        const size_t cut = (size_t) (2 * sr);
        const double redTail = rmsDb(in[0], tail, cut) - rmsDb(y, tail, cut);
        const auto voi = inside(s.voiced, sr, true, 0.1, 3.0);
        const double lvl = frameLevelChange(y, mix, voi, cut);
        CHECK(redTail > 3.0, "echo after the phrases down by %.1f dB", redTail);
        CHECK(lvl > -1.5 && lvl < 0.2, "inside the phrases: %+.2f dB (a little of the echo under the voice)", lvl);
        tu::writeWav(outDir + "/echo_in.wav", { in[0] }, (int) sr);
        tu::writeWav(outDir + "/echo_out.wav", { y }, (int) sr);
    }

    // ------------------------------------------------------------------ 1.2: the voice keeps its brightness
    // Hiss, room tone and people further away under a singer, every stage on: in the phrases, the
    // voice's high bands (presence, air) must come out as bright as the clean voice, not duller.
    std::printf("[timbre]\n");
    {
        Session s = makeSession(sr, 40, 111);
        const size_t n = s.mix.size();
        // a real voice is darker than the synthetic singer: its top end (presence, air) falls off
        // and sits close to the hiss of a home recording
        {
            tu::Biquad lp1, lp2;
            lp1.set(tu::Biquad::LowPass, 3500, 0.6, 0, sr);
            lp2.set(tu::Biquad::LowPass, 3500, 0.6, 0, sr);
            std::mt19937 rng(115);
            std::normal_distribution<float> nd(0, 1);
            tu::Biquad air;
            air.set(tu::Biquad::HighPass, 6000, 0.7, 0, sr);
            for (size_t i = 0; i < n; ++i) {
                float v = lp2.process(lp1.process(s.lead[i]));
                // breath "air" while singing
                if (s.voiced[i]) v += (float) tu::dbToAmp(-52) * 3.0f * air.process(nd(rng));
                s.lead[i] = v;
            }
            s.mix = s.lead;
        }
        std::vector<float> bg = tu::pinkNoise(n, -64, 112);
        add(bg, tu::whiteNoise(n, -60, 113));
        {
            std::vector<uint8_t> v2;
            std::vector<Phrase> far;
            for (double t = 0.2; t < 39; t += 0.47) far.push_back({ t, 0.3, 50 + std::fmod(t * 7, 5) });
            add(bg, tu::singPhrases(sr, 40, far, v2, 114, -42.0, 0.9));
        }
        add(s.mix, bg);
        Chans in = { s.mix };
        Engine e; e.prepare(sr, 1);
        analyse(e, in, nullptr);
        Engine e2; e2.prepare(sr, 1); e2.setLearned(e.getLearned());
        Params p; p.noiseOn = p.gateOn = p.ambOn = p.reverbOn = true;
        Chans out = run(e2, p, in, nullptr, 512);
        const auto y = aligned(out[0], e2.latencySamples());
        const auto voi = inside(s.voiced, sr, true, 0.1, 3.0);
        const size_t cut = (size_t) (2 * sr);
        const auto bl = bandLevels(s.lead, sr, voi, cut), bo = bandLevels(y, sr, voi, cut), bi = bandLevels(s.mix, sr, voi, cut);
        std::printf("  bands (output vs clean voice, input vs clean voice):");
        double worstHigh = 0;
        for (int b = 3; b < 8; ++b) {
            std::printf(" %.0f+ %+.1f (%+.1f)", kBandEdges[b], bo[(size_t) b] - bl[(size_t) b], bi[(size_t) b] - bl[(size_t) b]);
            if (b >= 5) worstHigh = std::min(worstHigh, bo[(size_t) b] - bl[(size_t) b]);
        }
        std::printf("\n");
        CHECK(worstHigh > -1.0, "the voice is not muffled: its high bands lose at most %.1f dB", -worstHigh);
        tu::writeWav(outDir + "/timbre_in.wav", { in[0] }, (int) sr);
        tu::writeWav(outDir + "/timbre_out.wav", { y }, (int) sr);
    }

    // ------------------------------------------------------------------ a real vocal (optional)
    // The renders are written to outDir only (never to the repository).
    if (voicePath) {
        std::printf("[real vocal: %s]\n", voicePath);
        std::vector<std::vector<float>> ch; int vsr = 0;
        if (tu::readWav(voicePath, ch, vsr)) {
            const size_t n = ch[0].size();
            std::vector<float> x(n);
            for (size_t i = 0; i < n; ++i) { float s = 0; for (auto& c : ch) s += c[i]; x[i] = s / ch.size(); }
            // phrases / silences of the recording itself (2048-sample frames)
            std::vector<uint8_t> loud(n, 0), quiet(n, 0);
            for (size_t s0 = 0; s0 + 2048 <= n; s0 += 2048) {
                double e2 = 0; for (size_t i = s0; i < s0 + 2048; ++i) e2 += (double) x[i] * x[i];
                const double l = tu::powToDb(e2 / 2048);
                for (size_t i = s0; i < s0 + 2048; ++i) { loud[i] = l > -32.0; quiet[i] = l < -45.0; }
            }
            // 1) the recording as it is: what does the diagnostic say, what does it remove
            {
                Chans in = { x };
                Engine e; e.prepare(vsr, 1);
                const Report r = analyse(e, in, nullptr); showStats("as recorded", r);
                Params p; p.noiseOn = r.noiseFound; p.humOn = r.humFound; p.rumbleOn = r.rumbleFound; p.gateOn = r.ambienceFound;
                std::printf("  as recorded: noise %d (%.1f dBFS, lead %.1f), hum %d, rumble %d, ambience %d\n",
                            r.noiseFound, r.noiseDb, r.leadDb, r.humFound, r.rumbleFound, r.ambienceFound);
                Chans out = run(e, p, in, nullptr, 512);
                const int L = e.latencySamples();
                const auto y = aligned(out[0], L);
                const double lvl = frameLevelChange(y, x, loud, (size_t) L);
                std::printf("  as recorded: silences %.1f dB quieter, phrases %+.2f dB\n",
                            rmsDb(x, quiet, (size_t) L) - rmsDb(y, quiet, (size_t) L), lvl);
                CHECK(std::fabs(lvl) < 0.3, "real vocal as recorded: level of the phrases unchanged (%+.2f dB)", lvl);
                tu::writeWav(outDir + "/voice_raw_in.wav", { x }, vsr);
                tu::writeWav(outDir + "/voice_raw_out.wav", { y }, vsr);
            }
            // 1b) a longer take (the same one three times): only the singer's breaths between the
            //     phrases, which must not be taken for people talking around
            {
                std::vector<float> x3;
                for (int k = 0; k < 3; ++k) x3.insert(x3.end(), x.begin(), x.end());
                Chans in = { x3 };
                Engine e; e.prepare(vsr, 1);
                const Report r = analyse(e, in, nullptr); showStats("take x3", r);
                CHECK(! r.ambienceFound, "real vocal, longer take: the breaths are not taken for voices around (moving parts %.1f dB flat)",
                      r.activeFlatnessDb);
            }
            // 2) the same take in a difficult home session: headphone bleed of an instrumental
            //    (side-chain connected), air, mains hum with harmonics. As in a real session,
            //    the instrumental plays a 4 s intro before the voice comes in.
            {
                const size_t intro = (size_t) (4 * vsr), m = n + intro;
                std::vector<float> xs(m, 0.0f);
                std::copy(x.begin(), x.end(), xs.begin() + (ptrdiff_t) intro);
                std::vector<uint8_t> loud2(m, 0), quiet2(m, 0);
                for (size_t s0 = 0; s0 + 2048 <= m; s0 += 2048) {
                    double e2 = 0; for (size_t i = s0; i < s0 + 2048; ++i) e2 += (double) xs[i] * xs[i];
                    const double l = tu::powToDb(e2 / 2048);
                    for (size_t i = s0; i < s0 + 2048; ++i) { loud2[i] = l > -32.0; quiet2[i] = l < -45.0; }
                }
                Chans side(2);
                tu::beat(vsr, m, side[0], side[1]);
                std::vector<float> mono(m), shell(m), mix = xs;
                for (size_t i = 0; i < m; ++i) mono[i] = 0.5f * (side[0][i] + side[1][i]);
                tu::Biquad hp, pk; hp.set(tu::Biquad::HighPass, 400, 0.6, 0, vsr); pk.set(tu::Biquad::Peak, 3000, 1.0, 6, vsr);
                for (size_t i = 0; i < m; ++i) shell[i] = pk.process(hp.process(mono[i]));
                const int d1 = (int) (0.0023 * vsr), d2 = d1 + (int) (0.011 * vsr);
                std::vector<float> bleed(m, 0.0f);
                for (size_t i = 0; i < m; ++i) {
                    float v = 0;
                    if ((long) i - d1 >= 0) v += (float) tu::dbToAmp(-28) * shell[i - (size_t) d1];
                    if ((long) i - d2 >= 0) v += (float) tu::dbToAmp(-38) * shell[i - (size_t) d2];
                    bleed[i] = v;
                }
                add(mix, bleed);
                add(mix, tu::pinkNoise(m, -60, 21));
                for (size_t i = 0; i < m; ++i)
                    mix[i] += (float) (tu::dbToAmp(-52) * std::sin(2 * M_PI * 50 * i / vsr) + tu::dbToAmp(-56) * std::sin(2 * M_PI * 150 * i / vsr + 1));
                Chans in = { mix };
                Engine e; e.prepare(vsr, 1);
                const Report r = analyse(e, in, &side); showStats("home session", r);
                std::printf("  home session: noise %d (%.1f), hum %d (%.0f Hz), rumble %d, bleed %d (%.1f dBFS), ambience %d\n",
                            r.noiseFound, r.noiseDb, r.humFound, r.humHz, r.rumbleFound, r.bleedFound, r.bleedDb, r.ambienceFound);
                CHECK(r.noiseFound && r.humFound && r.bleedFound, "real vocal, home session: air, hum and headphone bleed found");
                CHECK(! r.ambienceFound, "real vocal, home session: no voices around reported");
                Params p; p.noiseOn = r.noiseFound; p.humOn = r.humFound; p.rumbleOn = r.rumbleFound; p.bleedOn = r.bleedFound;
                p.gateOn = r.ambienceFound;
                Chans out = run(e, p, in, &side, 512);
                const int L = e.latencySamples();
                const auto y = aligned(out[0], L);
                const double lvl = frameLevelChange(y, xs, loud2, (size_t) L);
                CHECK(std::fabs(lvl) < 0.3, "real vocal, home session: level of the phrases unchanged (%+.2f dB)", lvl);
                // the intro: only what was added (bleed, hum, air) - the take itself is silent there
                std::vector<uint8_t> introMask(m, 0);
                std::fill(introMask.begin() + (ptrdiff_t) (2 * vsr), introMask.begin() + (ptrdiff_t) intro - 2048, 1);
                const double introIn = rmsDb(mix, introMask), introOut = rmsDb(y, introMask);
                CHECK(introIn - introOut > 18, "real vocal, home session: instrumental intro (bleed + hum + air) %.1f -> %.1f dBFS",
                      introIn, introOut);
                // The phrases, band by band, against the take itself. The take has its own
                // breaths and hiss, which the processing may lower too: what is checked is that
                // the voice bands are untouched and that what was added on top of the take is
                // mostly gone.
                const auto bc = bandLevels(xs, vsr, loud2, (size_t) L), bi = bandLevels(mix, vsr, loud2, (size_t) L),
                           bo = bandLevels(y, vsr, loud2, (size_t) L);
                double worstVoice = 0, worstLeft = 0;
                std::printf("  phrases, dB vs the take per band (added -> left):");
                for (size_t b = 0; b < 9; ++b) {
                    std::printf(" %.0f+ %+.1f->%+.1f", kBandEdges[b], bi[b] - bc[b], bo[b] - bc[b]);
                    if (b >= 1 && b <= 7) worstVoice = std::max(worstVoice, std::fabs(bo[b] - bc[b]));
                    if (bi[b] - bc[b] > 0.5) worstLeft = std::max(worstLeft, (bo[b] - bc[b]) / (bi[b] - bc[b]));
                }
                std::printf("\n");
                CHECK(worstVoice < 0.75, "real vocal, home session: voice bands 100 Hz - 12.8 kHz within %.2f dB of the take", worstVoice);
                CHECK(worstLeft < 0.5, "real vocal, home session: under the voice, at most %.0f%% of what was added is left (in dB)",
                      100 * worstLeft);
                tu::writeWav(outDir + "/voice_session_in.wav", { mix }, vsr);
                tu::writeWav(outDir + "/voice_session_side.wav", side, vsr);
                tu::writeWav(outDir + "/voice_session_out.wav", { y }, vsr);
                e.reset();
                Params pr = p; pr.listenRemoved = true;
                Chans rem = run(e, pr, in, &side, 512);
                tu::writeWav(outDir + "/voice_session_removed.wav", { aligned(rem[0], L) }, vsr);
            }
        }
    }

    std::printf(failures ? "\n%d FAILURE(S)\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
