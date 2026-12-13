// Diagnostic Musique EQ — engine tests: analog-matched accuracy, transparency, smoothness (no clicks),
// dynamic bands, mid/side, solo, stability, CPU.
#include "../src/dsp/Eq.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace deq;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("  FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const double kPi = 3.14159265358979323846;

static double rmsDb(const std::vector<float>& x, size_t from) {
    double s = 0; for (size_t i = from; i < x.size(); ++i) s += (double) x[i] * x[i];
    return 10.0 * std::log10(s / (double) (x.size() - from) + 1e-30);
}
static std::vector<float> sine(double hz, double amp, double fs, size_t n) {
    std::vector<float> x(n); for (size_t i = 0; i < n; ++i) x[i] = (float) (amp * std::sin(2 * kPi * hz * (double) i / fs)); return x;
}
// runs a mono signal through an engine with the given parameters (prepared fresh)
static std::vector<float> run(const Params& p, std::vector<float> x, double fs) {
    Equalizer e; e.setParams(p); e.prepare(fs, 512);
    for (size_t pos = 0; pos < x.size(); pos += 512) {
        float* ch[1] = { x.data() + pos };
        e.process(ch, 1, (int) std::min<size_t>(512, x.size() - pos));
    }
    return x;
}
static double maxStep(const std::vector<float>& y, size_t from, size_t to) {
    double m = 0; for (size_t i = from + 1; i < to; ++i) m = std::max(m, std::abs((double) y[i] - y[i - 1])); return m;
}

static void testAccuracy() {
    std::printf("analog-matched accuracy\n");
    const double rates[] = { 44100, 48000, 96000 };
    double worstBell = 0, worstShelf = 0, worstCut = 0;
    for (double fs : rates) {
        auto check = [&](BandParams b, double& worst) {
            Biquad s[kMaxSections];
            const int n = designBand(b, fs, b.gain, s);
            for (double hz = 20; hz < 0.9 * 0.5 * fs; hz *= 1.03) {
                const double ref = analogBandDb(b, hz, b.gain);
                if (ref < (b.type == LowCut || b.type == HighCut ? -24.0 : -60.0)) continue;   // a cut's stop band
                const double d = std::abs(bandDb(s, n, fs, hz) - ref);
                worst = std::max(worst, d);
            }
        };
        for (double f : { 50.0, 200.0, 1000.0, 5000.0, 10000.0, 16000.0 })
            for (double g : { -18.0, -6.0, 6.0, 18.0 })
                for (double q : { 0.5, 1.0, 3.0 }) {
                    BandParams b; b.on = true; b.type = Bell; b.freq = (float) f; b.gain = (float) g; b.q = (float) q;
                    check(b, worstBell);
                }
        for (double f : { 60.0, 300.0, 3000.0, 8000.0 })
            for (double g : { -12.0, 12.0 }) {
                BandParams b; b.on = true; b.gain = (float) g; b.q = 0.71f; b.freq = (float) f;
                b.type = LowShelf; check(b, worstShelf);
                b.type = HighShelf; check(b, worstShelf);
            }
        for (double f : { 30.0, 120.0, 2000.0, 12000.0 })
            for (int sl = 0; sl < kNumSlopes; ++sl) {
                BandParams b; b.on = true; b.freq = (float) f; b.slope = sl; b.q = 0.71f;
                b.type = LowCut; check(b, worstCut);
                b.type = HighCut; check(b, worstCut);
            }
    }
    std::printf("  worst deviation from the analog curve below 0.9 x Nyquist (cuts: down to -24 dB): bells %.2f dB, shelves %.2f dB, cuts %.2f dB\n",
                worstBell, worstShelf, worstCut);
    CHECK(worstBell < 2.0, "bells deviate %.2f dB", worstBell);
    CHECK(worstShelf < 1.0, "shelves deviate %.2f dB", worstShelf);
    CHECK(worstCut < 3.0, "cuts deviate %.2f dB", worstCut);
}

static void testTransparentAndGain() {
    std::printf("transparency and measured gain\n");
    const double fs = 48000;
    std::mt19937 rng(1); std::normal_distribution<float> nd(0, 0.2f);
    std::vector<float> x(48000); for (auto& v : x) v = nd(rng);
    Params p;                                     // every band off
    auto y = run(p, x, fs);
    double maxDiff = 0; for (size_t i = 0; i < x.size(); ++i) maxDiff = std::max(maxDiff, std::abs((double) y[i] - x[i]));
    std::printf("  all bands off: max difference %.1e\n", maxDiff);
    CHECK(maxDiff == 0.0, "not transparent (%.1e)", maxDiff);

    p.band[2].on = true; p.band[2].type = Bell; p.band[2].freq = 1000; p.band[2].gain = 6; p.band[2].q = 1;
    auto s = sine(1000, 0.25, fs, 48000);
    const double g = rmsDb(run(p, s, fs), 24000) - rmsDb(s, 24000);
    std::printf("  bell +6 dB at 1 kHz: measured %+.2f dB\n", g);
    CHECK(std::abs(g - 6.0) < 0.1, "bell gain %.2f", g);
    p.band[2].type = HighShelf; p.band[2].freq = 8000; p.band[2].gain = 6; p.band[2].q = 0.71f;
    auto s2 = sine(18000, 0.25, 44100, 44100);
    const double g2 = rmsDb(run(p, s2, 44100), 22050) - rmsDb(s2, 22050);
    std::printf("  high shelf +6 dB at 8 kHz, at 18 kHz (44.1 kHz): %+.2f dB (analog %+.2f)\n", g2, analogBandDb(p.band[2], 18000, 6));
    CHECK(std::abs(g2 - analogBandDb(p.band[2], 18000, 6)) < 0.5, "shelf near Nyquist %.2f", g2);
}

static void testNoClicks() {
    std::printf("no clicks\n");
    const double fs = 48000;
    const size_t n = 96000;
    auto x = sine(1000, 0.5, fs, n);
    const double finalSlope = 0.5 * 4.0 * 2 * kPi * 1000 / fs;   // largest step of the sine once boosted 12 dB
    // gain jump, frequency jump, type change, band switched on and off, during playback
    struct Step { const char* what; void (*apply)(Params&); };
    const Step steps[] = {
        { "gain 0 -> +12 dB", [](Params& p) { p.band[0].gain = 12; } },
        { "frequency 1 kHz -> 3 kHz +12", [](Params& p) { p.band[0].freq = 3000; p.band[0].gain = 12; } },
        { "type bell -> low cut 48 dB", [](Params& p) { p.band[0].type = LowCut; p.band[0].slope = 5; p.band[0].freq = 2000; } },
        { "band switched off", [](Params& p) { p.band[0].on = false; } },
    };
    for (const auto& st : steps) {
        Params p; p.band[0].on = true; p.band[0].type = Bell; p.band[0].freq = 1000; p.band[0].gain = 0; p.band[0].q = 1;
        Equalizer e; e.setParams(p); e.prepare(fs, 256);
        std::vector<float> y = x;
        bool applied = false;
        for (size_t pos = 0; pos < n; pos += 256) {
            if (! applied && pos >= n / 2) { st.apply(p); e.setParams(p); applied = true; }
            float* ch[1] = { y.data() + pos }; e.process(ch, 1, 256);
        }
        const double step = maxStep(y, n / 2 - 10, n / 2 + 4800);
        std::printf("  %-28s largest sample step %.4f (limit %.4f)\n", st.what, step, finalSlope * 1.05);
        CHECK(step <= finalSlope * 1.05, "click on '%s' (%.4f)", st.what, step);
    }
}

static void testDynamic() {
    std::printf("dynamic band\n");
    const double fs = 48000;
    Params p; auto& b = p.band[3];
    b.on = true; b.type = Bell; b.freq = 3000; b.gain = 0; b.q = 2; b.dynRange = -12; b.dynThreshold = -30;
    auto loud = sine(3000, std::pow(10, -10 / 20.0), fs, 48000);
    auto quiet = sine(3000, std::pow(10, -45 / 20.0), fs, 48000);
    const double gl = rmsDb(run(p, loud, fs), 24000) - rmsDb(loud, 24000);
    const double gq = rmsDb(run(p, quiet, fs), 24000) - rmsDb(quiet, 24000);
    std::printf("  range -12 dB, threshold -30 dBFS: loud tone %+.2f dB, quiet tone %+.2f dB\n", gl, gq);
    CHECK(gl < -11.0 && gl > -12.5, "loud tone %.2f", gl);
    CHECK(std::abs(gq) < 0.2, "quiet tone %.2f", gq);
    // a low band: the envelope must not ripple (distortion): compare the 2nd harmonic
    Params p2; auto& c = p2.band[1];
    c.on = true; c.type = Bell; c.freq = 80; c.gain = 0; c.q = 1; c.dynRange = -6; c.dynThreshold = -30;
    auto lo = sine(80, 0.3, fs, 96000);
    auto y = run(p2, lo, fs);
    double re = 0, im = 0; for (size_t i = 48000; i < y.size(); ++i) { re += y[i] * std::cos(2 * kPi * 160 * i / fs); im += y[i] * std::sin(2 * kPi * 160 * i / fs); }
    double f1r = 0, f1i = 0; for (size_t i = 48000; i < y.size(); ++i) { f1r += y[i] * std::cos(2 * kPi * 80 * i / fs); f1i += y[i] * std::sin(2 * kPi * 80 * i / fs); }
    const double h2 = 20 * std::log10(std::hypot(re, im) / std::hypot(f1r, f1i) + 1e-12);
    std::printf("  80 Hz band pressed 6 dB: 2nd harmonic %.1f dB below the tone\n", -h2);
    CHECK(h2 < -60.0, "low band distorts (%.1f dB)", h2);
}

static void testMidSideSolo() {
    std::printf("mid/side and solo\n");
    const double fs = 48000; const size_t n = 48000;
    auto s = sine(1000, 0.25, fs, n);
    auto runStereo = [&](const Params& p, std::vector<float> L, std::vector<float> R) {
        Equalizer e; e.setParams(p); e.prepare(fs, 512);
        for (size_t pos = 0; pos < n; pos += 512) { float* ch[2] = { L.data() + pos, R.data() + pos }; e.process(ch, 2, (int) std::min<size_t>(512, n - pos)); }
        return std::make_pair(L, R);
    };
    Params p; p.band[0].on = true; p.band[0].freq = 1000; p.band[0].gain = 12; p.band[0].q = 1; p.band[0].place = Side;
    auto mono = runStereo(p, s, s);                                    // L = R: nothing on the side
    const double dm = rmsDb(mono.first, 1000) - rmsDb(s, 1000);
    std::vector<float> inv(s); for (auto& v : inv) v = -v;
    auto wide = runStereo(p, s, inv);                                  // L = -R: all side
    const double dw = rmsDb(wide.first, 24000) - rmsDb(s, 24000);
    std::printf("  side band +12 dB: centred signal %+.3f dB, side signal %+.2f dB\n", dm, dw);
    CHECK(std::abs(dm) < 0.001, "side band changed the centre (%.3f)", dm);
    CHECK(std::abs(dw - 12) < 0.2, "side band gain %.2f", dw);

    Params q; q.band[4].on = true; q.band[4].freq = 1000; q.band[4].q = 2; q.solo = 4;
    const double in1k = rmsDb(run(q, s, fs), 24000) - rmsDb(s, 24000);
    auto lo = sine(100, 0.25, fs, n);
    const double in100 = rmsDb(run(q, lo, fs), 24000) - rmsDb(lo, 24000);
    std::printf("  solo of a 1 kHz band: 1 kHz %+.2f dB, 100 Hz %+.1f dB\n", in1k, in100);
    CHECK(std::abs(in1k) < 0.3 && in100 < -20, "solo %.2f / %.1f", in1k, in100);

    Params a; a.autoGain = true; a.band[2].on = true; a.band[2].freq = 1000; a.band[2].gain = 6; a.band[2].q = 0.7f;
    std::printf("  auto gain for a wide +6 dB bell: %+.2f dB\n", autoGainFor(a, fs));
    CHECK(autoGainFor(a, fs) < -1.0, "auto gain %.2f", autoGainFor(a, fs));
}

static void testStabilityAndCpu() {
    std::printf("stability and CPU\n");
    {   // a host may open the window (analyser) before preparing the plug-in
        Equalizer fresh; std::vector<float> a(Equalizer::kScope), b(Equalizer::kScope);
        fresh.copyScope(a.data(), b.data(), Equalizer::kScope);
        std::printf("  analyser read before prepare: ok\n");
    }
    const double fs = 48000;
    std::mt19937 rng(3); std::uniform_real_distribution<float> u(0, 1); std::normal_distribution<float> nd(0, 0.3f);
    Equalizer e; Params p; e.setParams(p); e.prepare(fs, 512);
    std::vector<float> L(512), R(512);
    bool finite = true; double peak = 0;
    for (int blk = 0; blk < 4000; ++blk) {
        if (blk % 20 == 0)
            for (auto& b : p.band) {
                b.on = u(rng) < 0.8f; b.type = (int) (u(rng) * kNumTypes) % kNumTypes; b.freq = 10.0f * std::pow(2200.0f, u(rng));
                b.gain = -30 + 60 * u(rng); b.q = 0.1f * std::pow(400.0f, u(rng)); b.slope = (int) (u(rng) * kNumSlopes) % kNumSlopes;
                b.place = (int) (u(rng) * kNumPlaces) % kNumPlaces; b.dynRange = u(rng) < 0.3f ? -24 + 48 * u(rng) : 0; b.dynThreshold = -60 * u(rng);
            }
        p.solo = u(rng) < 0.05f ? (int) (u(rng) * 8) : -1;
        e.setParams(p);
        for (int i = 0; i < 512; ++i) { L[i] = nd(rng); R[i] = nd(rng); }
        float* ch[2] = { L.data(), R.data() }; e.process(ch, 2, 512);
        for (int i = 0; i < 512; ++i) { finite = finite && std::isfinite(L[i]) && std::isfinite(R[i]); peak = std::max(peak, (double) std::abs(L[i])); }
    }
    std::printf("  random settings for 43 s: finite %d, peak %.1f\n", finite, peak);
    CHECK(finite && peak < 1000, "unstable (finite %d, peak %.1f)", finite, peak);

    Params c;
    const int types[kBands] = { LowCut, LowShelf, Bell, Bell, Bell, Bell, HighShelf, HighCut };
    for (int i = 0; i < kBands; ++i) {
        auto& b = c.band[i]; b.on = true; b.type = types[i]; b.freq = 40.0f * std::pow(2.0f, (float) i * 1.1f); b.gain = (i % 2 ? 4.0f : -3.0f);
        b.q = 1; b.slope = 5; b.place = i == 5 ? Side : Stereo; b.dynRange = (i == 3 || i == 5) ? -6.0f : 0.0f; b.dynThreshold = -30;
    }
    Equalizer f; f.setParams(c); f.prepare(fs, 512);
    const int blocks = (int) (60 * fs / 512);
    const auto t0 = std::chrono::steady_clock::now();
    for (int blk = 0; blk < blocks; ++blk) {
        for (int i = 0; i < 512; ++i) { L[i] = nd(rng); R[i] = nd(rng); }
        float* ch[2] = { L.data(), R.data() }; f.process(ch, 2, 512);
    }
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  8 bands (48 dB cuts, 2 dynamic, 1 side), stereo 48 kHz: %.2f %% of a core\n", 100.0 * sec / 60.0);
    CHECK(sec / 60.0 < 0.05, "too heavy (%.1f %%)", 100.0 * sec / 60.0);
}

int main() {
    testAccuracy();
    testTransparentAndGain();
    testNoClicks();
    testDynamic();
    testMidSideSolo();
    testStabilityAndCpu();
    std::printf(failures == 0 ? "ALL TESTS PASSED\n" : "%d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
