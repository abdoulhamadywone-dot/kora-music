// Diagnostic Musique Compresseur — DSP tests (developer / CI tool, not shipped).
//   compresseur_tests [output folder] [voice.wav]
#include "../src/dsp/Comp.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
using dees::Svf;
using comp::Params;
using comp::Engine;
static int failures = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); std::printf("  %s ", ok_ ? "ok:  " : "FAIL:"); std::printf(__VA_ARGS__); std::printf("\n"); if (!ok_) ++failures; } while (0)
static const double sr = 48000.0;

// ---------------------------------------------------------------- WAV
static std::vector<float> readWav(const std::string& path, int& rate) {
    std::vector<float> out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    std::vector<uint8_t> d; uint8_t buf[65536]; size_t r;
    while ((r = std::fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + r);
    std::fclose(f);
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) != 0) return out;
    size_t pos = 12; int ch = 1, bits = 16, fmt = 1;
    while (pos + 8 <= d.size()) {
        uint32_t len; std::memcpy(&len, &d[pos + 4], 4);
        if (std::memcmp(&d[pos], "fmt ", 4) == 0) {
            uint16_t v; std::memcpy(&v, &d[pos + 8], 2); fmt = v; std::memcpy(&v, &d[pos + 10], 2); ch = v;
            uint32_t s; std::memcpy(&s, &d[pos + 12], 4); rate = (int) s; std::memcpy(&v, &d[pos + 22], 2); bits = v;
        } else if (std::memcmp(&d[pos], "data", 4) == 0) {
            const size_t frames = std::min<size_t>(len, d.size() - pos - 8) / (size_t) (ch * bits / 8);
            for (size_t i = 0; i < frames; ++i) {
                float s = 0;
                for (int c = 0; c < ch; ++c) {
                    const uint8_t* q = &d[pos + 8 + (i * (size_t) ch + (size_t) c) * (size_t) (bits / 8)];
                    if (fmt == 3 && bits == 32) { float v; std::memcpy(&v, q, 4); s += v; }
                    else if (bits == 16) { int16_t v; std::memcpy(&v, q, 2); s += (float) v / 32768.0f; }
                    else if (bits == 24) { int32_t v = (q[0] << 8) | (q[1] << 16) | (q[2] << 24); s += (float) v / 2147483648.0f; }
                }
                out.push_back(s / (float) ch);
            }
            break;
        }
        pos += 8 + len + (len & 1);
    }
    return out;
}
static void writeWav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t) l.size(), bytes = n * 4;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(2); w32((uint32_t) sr); w32((uint32_t) sr * 4); w16(4); w16(16);
    std::fwrite("data", 1, 4, f); w32(bytes);
    for (uint32_t i = 0; i < n; ++i)
        for (float v : { l[i], r[i] }) { int16_t s = (int16_t) std::lround(std::clamp(v, -1.0f, 1.0f) * 32767); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

// ---------------------------------------------------------------- a singer with hisses
struct Seg { size_t a, b; bool hiss; };
struct Take { std::vector<float> x; std::vector<Seg> segs; };

static Take makeTake(float gain, bool hardBursts = false) {
    std::mt19937 rng(11);
    std::normal_distribution<float> nd(0, 1);
    Take t;
    // vowel formants (a, e, i): the "i" is bright, it must not be taken for a hiss
    const float F[3][3] = { { 750, 1200, 2600 }, { 450, 1900, 2600 }, { 300, 2300, 3100 } };
    struct Part { double len; int kind; };   // kind: 0..2 vowel, 3 "s", 4 "ch", 5 "t"
    const std::vector<Part> parts = { { 0.5, 0 }, { 0.16, 3 }, { 0.45, 2 }, { 0.14, 4 }, { 0.5, 1 }, { 0.05, 5 }, { 0.45, 0 }, { 0.18, 3 },
                                      { 0.5, 2 }, { 0.15, 4 }, { 0.45, 1 }, { 0.17, 3 }, { 0.5, 0 } };
    double ph = 0;
    float fz[3][2] = {};
    float bp[3][2] = {};
    for (const auto& p : parts) {
        const size_t n = (size_t) (p.len * sr), a = t.x.size();
        for (size_t i = 0; i < n; ++i) {
            const double tt = (double) (a + i) / sr;
            const float env = (float) std::min({ 1.0, i / (0.012 * sr), (n - i) / (0.012 * sr) });
            float y = 0;
            if (p.kind <= 2) {
                const double f0 = 220.0 * std::pow(2.0, 0.2 / 12.0 * std::sin(2 * 3.14159 * 5.2 * tt));
                ph += f0 / sr; if (ph >= 1) ph -= 1;
                double g = 0;
                for (int h = 1; h <= 60 && h * f0 < 0.45 * sr; ++h) g += std::sin(2 * 3.14159265 * h * ph) / h;
                const float s = (float) (0.3 * g) + 0.002f * nd(rng);
                for (int k = 0; k < 3; ++k) {
                    const float B = 90 + 30 * k, r = std::exp(-3.14159f * B / (float) sr), c = 2 * r * std::cos(2 * 3.14159f * F[p.kind][k] / (float) sr);
                    const float v = (1 - r) * s + c * fz[k][0] - r * r * fz[k][1];
                    fz[k][1] = fz[k][0]; fz[k][0] = v;
                    y += (k == 0 ? 1.0f : k == 1 ? 0.8f : 0.6f) * v;
                }
                y *= 2.0f;
                // a hard, short ring at 4 kHz now and then on the vowels (what REDEESSER should smooth)
                if (hardBursts && std::fmod(tt, 0.75) < 0.06) y += 0.06f * (float) std::sin(2 * 3.14159265 * 4000.0 * tt);
            } else {
                // hisses: noise through a band (s: 5-9 kHz, ch: 2.5-6 kHz, t: short and wide)
                const float fc = p.kind == 3 ? 6800.0f : p.kind == 4 ? 4200.0f : 5500.0f, q = p.kind == 3 ? 1.2f : 1.0f;
                float v = nd(rng);
                for (int k = 0; k < 2; ++k) {
                    const float r = std::exp(-3.14159f * fc / q / (float) sr), c = 2 * r * std::cos(2 * 3.14159f * fc / (float) sr);
                    const float o = (1 - r) * v + c * bp[k][0] - r * r * bp[k][1];
                    bp[k][1] = bp[k][0]; bp[k][0] = o; v = o;
                }
                y = v * (p.kind == 5 ? 1.6f : 1.1f);
            }
            t.x.push_back(gain * env * y);
        }
        t.segs.push_back({ a + (size_t) (0.02 * sr), a + n - (size_t) (0.02 * sr), p.kind >= 3 });
    }
    return t;
}

// ---------------------------------------------------------------- helpers
struct Out { std::vector<float> l, r; int latency = 0; float maxGr = 0; };
static Out run(const std::vector<float>& in, const Params& p, int block = 256) {
    Engine e;
    e.prepare(sr, 1024);
    Out o; o.latency = e.latencySamples();
    std::vector<float> x = in;
    x.resize(in.size() + (size_t) o.latency, 0.0f);
    o.l.assign(x.size(), 0.0f); o.r.assign(x.size(), 0.0f);
    size_t pos = 0; int b = 0;
    while (pos < x.size()) {
        const int n = (int) std::min<size_t>((size_t) (block > 0 ? block : (1 + (b * 97) % 700)), x.size() - pos);
        const float* ins[2] = { x.data() + pos, x.data() + pos };
        float* outs[2] = { o.l.data() + pos, o.r.data() + pos };
        e.process(ins, 2, outs, 2, n, p);
        o.maxGr = std::max(o.maxGr, e.grDb.load());
        pos += (size_t) n; ++b;
    }
    for (auto* v : { &o.l, &o.r }) v->erase(v->begin(), v->begin() + o.latency);
    return o;
}
// energy (dB) of x in [lo, hi] Hz over the segments of one kind
static float bandDb(const std::vector<float>& x, const std::vector<Seg>& segs, bool hiss, float lo, float hi) {
    Svf hp1, hp2, lp1, lp2;
    auto hpc = [&](float fc) { Svf::Coefs c = Svf::base(Svf::warp(fc, (float) sr), 1.4142f); c.m0 = 1; c.m1 = -1.4142f; c.m2 = -1; return c; };
    auto lpc = [&](float fc) { Svf::Coefs c = Svf::base(Svf::warp(fc, (float) sr), 1.4142f); c.m0 = 0; c.m1 = 0; c.m2 = 1; return c; };
    const auto H = hpc(lo), L = lpc(hi);
    std::vector<float> y(x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = lp2.process(lp1.process(hp2.process(hp1.process(x[i], H), H), L), L);
    double e = 0; size_t n = 0;
    for (const auto& s : segs) if (s.hiss == hiss) for (size_t i = s.a; i < s.b && i < y.size(); ++i) { e += (double) y[i] * y[i]; ++n; }
    return 10.0f * (float) std::log10(e / std::max<size_t>(n, 1) + 1e-20);
}
static float peak(const std::vector<float>& x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; }
static float rms(const std::vector<float>& x, double a, double b) {
    double e = 0; size_t n = 0;
    for (size_t i = (size_t) (a * sr); i < (size_t) (b * sr) && i < x.size(); ++i) { e += (double) x[i] * x[i]; ++n; }
    return 10.0f * (float) std::log10(e / (double) std::max<size_t>(n, 1) + 1e-20);
}
static std::vector<float> steps() {      // 1 kHz: soft 1 s, loud 1 s, soft 1.5 s
    std::vector<float> x((size_t) (3.5 * sr));
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = (double) i / sr;
        x[i] = (float) ((t >= 1.0 && t < 2.0 ? 0.5 : 0.05) * std::sin(2 * 3.14159265358979 * 1000.0 * t));
    }
    return x;
}
// spread between loud and quiet moments (50 ms windows, 90th - 25th percentile)
static float spread(const std::vector<float>& x) {
    std::vector<float> v;
    for (double t = 0; t + 0.05 < (double) x.size() / sr; t += 0.05) { const float d = rms(x, t, t + 0.05); if (d > -50) v.push_back(d); }
    std::sort(v.begin(), v.end());
    return v.empty() ? 0.0f : v[v.size() * 9 / 10] - v[v.size() / 4];
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string dir = argc > 1 ? argv[1] : "";
    auto save = [&](const char* n, const Out& o) { if (!dir.empty()) writeWav(dir + "/" + n + ".wav", o.l, o.r); };
    const Take take = makeTake(0.5f);
    const auto& x = take.x;

    std::printf("[neutre]\n");
    {
        Params p; p.compOn = false; p.softOn = false;
        Out o = run(x, p);
        float e = 0; for (size_t i = 0; i < x.size(); ++i) e = std::max(e, std::fabs(o.l[i] - x[i]));
        CHECK(e < 1e-5f, "all off: untouched (%.1e)", e);
        CHECK(o.latency < (int) (0.006 * sr), "latency %.1f ms", 1000.0 * o.latency / sr);
    }
    std::printf("[compression]\n");
    const auto st = steps();
    for (float ratio : { 2.0f, 4.0f, 8.0f, 20.0f }) {
        Params p; p.softOn = false; p.autoGain = false; p.amount = 0.6f; p.ratio = ratio;
        Out o = run(st, p);
        const float got = rms(st, 1.7, 1.95) - rms(o.l, 1.7, 1.95), want = comp::reductionDb(-6.02f, comp::thresholdDb(0.6f), ratio);
        CHECK(std::fabs(got - want) < 0.5f, "ratio %.0f:1 takes %.1f dB (curve: %.1f dB)", ratio, got, want);
        const float after = rms(st, 3.2, 3.45) - rms(o.l, 3.2, 3.45);
        CHECK(std::fabs(after - comp::reductionDb(-26.02f, comp::thresholdDb(0.6f), ratio)) < 0.5f, "  and lets go afterwards");
    }
    {
        Params f; f.softOn = false; f.autoGain = false; f.amount = 0.6f; f.attackMs = 0.5f;
        Params s = f; s.attackMs = 30.0f;
        const float a = rms(run(st, f).l, 1.002, 1.012), b = rms(run(st, s).l, 1.002, 1.012);
        CHECK(b > a + 3.0f, "a slow attack lets the punch through (%+.1f dB)", b - a);
        // distortion of a steady tone: what is left once the best-fitting sine is taken out
        for (double hz : { 100.0, 1000.0 }) {
            std::vector<float> tone((size_t) (2 * sr));
            for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * (float) std::sin(2 * 3.14159265358979 * hz * (double) i / sr);
            Params d; d.softOn = false; d.autoGain = false;
            const auto y = run(tone, d).l;
            const size_t i0 = (size_t) sr, len = (size_t) (0.5 * sr);
            double c = 0, q = 0, e = 0;
            for (size_t i = i0; i < i0 + len; ++i) { const double w = 2 * 3.14159265358979 * hz * (double) i / sr; c += y[i] * std::cos(w); q += y[i] * std::sin(w); e += (double) y[i] * y[i]; }
            const double tot = (c * c + q * q) * 2.0 / (double) len, thd = 10 * std::log10(std::max(1e-12, e - tot) / tot);
            CHECK(thd < -40.0, "clean at %.0f Hz: distortion %.0f dB", hz, thd);
        }
        Out o;
        Params m = f; m.mix = 0.0f;
        o = run(st, m);
        float e = 0; for (size_t i = 0; i < st.size(); ++i) e = std::max(e, std::fabs(o.l[i] - st[i]));
        CHECK(e < 1e-4f, "Mix 0 %%: the original (%.1e)", e);
    }
    {
        Params p; Out a = run(x, p, 0), b = run(x, p, 64);
        float e = 0; for (size_t i = 0; i < x.size(); ++i) e = std::max(e, std::fabs(a.l[i] - b.l[i]));
        CHECK(e < 1e-5f, "same result at any block size (%.1e)", e);
        std::vector<float> loud(x.size());
        for (size_t i = 0; i < x.size(); ++i) loud[i] = std::clamp(3.0f * x[i], -1.0f, 1.0f);
        p.amount = 1; p.ratio = 20; p.attackMs = 50; p.outDb = 12; p.soft = 1;
        const float pk = peak(run(loud, p).l);
        CHECK(std::isfinite(pk) && pk <= 1.0f, "everything pushed: never above 0 dB (%.3f)", pk);
    }
    std::printf("[adoucisseur]\n");
    {
        Params p; p.soft = 0; Params q; q.soft = 0.4f; Params f; f.soft = 1.0f;
        Out o0 = run(x, p), o1 = run(x, q), o2 = run(x, f);
        const float h0 = bandDb(o0.l, take.segs, true, 4000, 12000), hi = bandDb(x, take.segs, true, 4000, 12000);
        const float c1 = h0 - bandDb(o1.l, take.segs, true, 4000, 12000), c2 = h0 - bandDb(o2.l, take.segs, true, 4000, 12000);
        const float v0 = bandDb(o0.l, take.segs, false, 4000, 12000);
        const float v1 = bandDb(o1.l, take.segs, false, 4000, 12000) - v0, v2 = bandDb(o2.l, take.segs, false, 4000, 12000) - v0;
        std::printf("  (hisses: %+.1f dB after compression alone)\n", h0 - hi);
        CHECK(c1 > 2.5f && c2 > c1 + 2.0f, "hisses softened by %.1f dB at 40 %%, %.1f dB at 100 %%", c1, c2);
        CHECK(v1 > -1.0f && v2 > -2.0f, "the vowels keep their highs (%+.1f dB, %+.1f dB)", v1, v2);
    }
    std::printf("[cpu]\n");
    {
        const auto t0 = std::chrono::steady_clock::now();
        run(x, Params());
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        CHECK(s / (x.size() / sr) < 0.08, "%.2f %% of one core", 100 * s / (x.size() / sr));
    }
    int rate = 0;
    if (argc > 2) {
        auto v = readWav(argv[2], rate);
        if (!v.empty() && rate == (int) sr) {
            std::printf("[voix]\n");
            Params p; Out o = run(v, p);
            const double T = v.size() / sr;
            CHECK(spread(o.l) < spread(v) - 1.0f, "loud / quiet spread %.1f -> %.1f dB, reduction up to %.1f dB", spread(v), spread(o.l), o.maxGr);
            const float lv = rms(o.l, 0, T) - rms(v, 0, T);
            CHECK(std::fabs(lv) < 4.0f, "auto gain: level %+.1f dB, peak %.2f", lv, peak(o.l));
            save("1_original", { v, v, 0, 0 }); save("2_defaut", o);
            p.amount = 0.65f; p.attackMs = 3; p.soft = 0.0f; save("3_forte_sans_adoucisseur", run(v, p));
            p.soft = 0.7f; save("4_forte_avec_adoucisseur", run(v, p));
        }
    }
    std::printf(failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
