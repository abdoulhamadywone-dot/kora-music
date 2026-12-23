// POTAL — DSP tests (developer / CI tool, not shipped).
//   compresseur_tests [output folder] [voice.wav]
#include "../src/dsp/Comp.h"
#include <algorithm>
#include <array>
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

    auto modern = [] { Params p; p.model = comp::Moderne; return p; };
    std::printf("[neutre]\n");
    {
        Params p = modern(); p.compOn = false; p.softOn = false;
        Out o = run(x, p);
        float e = 0; for (size_t i = 0; i < x.size(); ++i) e = std::max(e, std::fabs(o.l[i] - x[i]));
        CHECK(e < 1e-5f, "all off: untouched (%.1e)", e);
        CHECK(o.latency < (int) (0.006 * sr), "latency %.1f ms", 1000.0 * o.latency / sr);
    }
    std::printf("[moderne]\n");
    const auto st = steps();
    for (float ratio : { 2.0f, 4.0f, 8.0f, 20.0f }) {
        Params p = modern(); p.softOn = false; p.autoGain = false; p.amount = 0.6f; p.ratio = ratio;
        Out o = run(st, p);
        const float got = rms(st, 1.7, 1.95) - rms(o.l, 1.7, 1.95), want = comp::reductionDb(-6.02f, comp::curveOf(p));
        CHECK(std::fabs(got - want) < 0.5f, "ratio %.0f:1 takes %.1f dB (curve: %.1f dB)", ratio, got, want);
        const float after = rms(st, 3.2, 3.45) - rms(o.l, 3.2, 3.45);
        CHECK(std::fabs(after - comp::reductionDb(-26.02f, comp::curveOf(p))) < 0.5f, "  and lets go afterwards");
    }
    {
        Params f = modern(); f.softOn = false; f.autoGain = false; f.amount = 0.6f; f.attackMs = 0.5f;
        Params s = f; s.attackMs = 30.0f;
        const float a = rms(run(st, f).l, 1.002, 1.012), b = rms(run(st, s).l, 1.002, 1.012);
        CHECK(b > a + 3.0f, "a slow attack lets the punch through (%+.1f dB)", b - a);
        // distortion of a steady tone: what is left once the best-fitting sine is taken out
        for (double hz : { 100.0, 1000.0 }) {
            std::vector<float> tone((size_t) (2 * sr));
            for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * (float) std::sin(2 * 3.14159265358979 * hz * (double) i / sr);
            Params d = modern(); d.softOn = false; d.autoGain = false;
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
        Params p = modern(); Out a = run(x, p, 0), b = run(x, p, 64);
        float e = 0; for (size_t i = 0; i < x.size(); ++i) e = std::max(e, std::fabs(a.l[i] - b.l[i]));
        CHECK(e < 1e-5f, "same result at any block size (%.1e)", e);
        std::vector<float> loud(x.size());
        for (size_t i = 0; i < x.size(); ++i) loud[i] = std::clamp(3.0f * x[i], -1.0f, 1.0f);
        p.amount = 1; p.ratio = 20; p.attackMs = 50; p.outDb = 12; p.soft = 1;
        const float pk = peak(run(loud, p).l);
        CHECK(std::isfinite(pk) && pk <= 1.0f, "everything pushed: never above 0 dB (%.3f)", pk);
    }
    std::printf("[lampe]\n");
    {
        Params p; p.model = comp::Lampe; p.softOn = false; p.autoGain = false; p.peakRed = 50;
        std::vector<float> t((size_t) (9 * sr));               // loud 0.3 s or 4 s, then soft
        auto rel = [&](double loud) {
            for (size_t i = 0; i < t.size(); ++i) { const double at = (double) i / sr; t[i] = (float) ((at > 0.5 && at < 0.5 + loud ? 0.5 : 0.01) * std::sin(2 * 3.14159265358979 * 1000 * at)); }
            const auto y = run(t, p).l;
            auto gr = [&](double at) { return rms(t, at, at + 0.02) - rms(y, at, at + 0.02); };
            const double e = 0.5 + loud;
            const float full = gr(e - 0.03);
            std::printf("  after %.1f s loud (%.1f dB): left %.0f %% at 0.15 s, %.0f %% at 1 s, %.0f %% at 4 s\n", loud, full, 100 * gr(e + 0.15) / full, 100 * gr(e + 1) / full, 100 * gr(e + 4) / full);
            return std::array<float, 4> { full, gr(e + 0.15) / full, gr(e + 1) / full, gr(e + 4) / full };
        };
        const auto a = rel(0.3), b = rel(4.0);
        CHECK(b[1] > 0.35f && b[1] < 0.65f, "half of the release is quick");
        CHECK(b[2] > a[2] + 0.1f && b[3] < 0.25f, "the second half is slow, slower after a long compression");
        Params l = p; l.limiter = true;
        CHECK(comp::reductionDb(-6, comp::curveOf(l)) > comp::reductionDb(-6, comp::curveOf(p)) + 3, "LIMITEUR holds more than COMPRESSEUR");
        Params h = p; h.hiFreq = 1;
        std::vector<float> hi((size_t) sr); for (size_t i = 0; i < hi.size(); ++i) hi[i] = 0.2f * (float) std::sin(2 * 3.14159265358979 * 8000.0 * (double) i / sr);
        CHECK(run(hi, h).maxGr > run(hi, p).maxGr + 3, "HF makes it listen to the treble");
    }
    std::printf("[transistor]\n");
    {
        float last = 0;
        static const char* ratioName[] = { "4", "8", "12", "20", "ALL" };
        for (int r = 0; r < 5; ++r) {
            Params p; p.softOn = false; p.autoGain = false; p.inputDb = 16; p.fetRatio = r; p.fetAttack = 7;
            const float gr = run(st, p).maxGr;
            CHECK(gr > last && gr < 30, "ratio %s: %.1f dB", ratioName[r], gr);
            last = gr - (r == 3 ? 3.0f : 0.0f);
        }
        CHECK(std::fabs(comp::fetAttackMs(1) - 0.8f) < 0.01f && std::fabs(comp::fetAttackMs(7) - 0.02f) < 0.001f && std::fabs(comp::fetReleaseMs(7) - 50) < 1, "attack 800 to 20 us, release 1100 to 50 ms");
        // colour: blue more than black, 2nd / 3rd harmonics, and no aliasing
        auto lines = [&](bool blue, double hz, bool alias) {
            std::vector<float> t((size_t) (2 * sr));
            for (size_t i = 0; i < t.size(); ++i) t[i] = 0.4f * (float) std::sin(2 * 3.14159265358979 * hz * (double) i / sr);
            Params p; p.softOn = false; p.blue = blue; p.inputDb = 6; p.fetRelease = 1;
            const auto y = run(t, p).l;
            double all = 0, harm = 0;
            const size_t i0 = (size_t) sr, len = (size_t) (0.5 * sr);
            for (size_t i = i0; i < i0 + len; ++i) all += (double) y[i] * y[i];
            double f0 = 0;
            for (int h = 1; h * hz < sr / 2; ++h) {
                double c = 0, q = 0;
                for (size_t i = i0; i < i0 + len; ++i) { const double w = 2 * 3.14159265358979 * hz * h * (double) i / sr; c += y[i] * std::cos(w); q += y[i] * std::sin(w); }
                const double e = (c * c + q * q) * 2.0 / (double) len;
                if (h == 1) f0 = e; else harm += e;
            }
            return 10 * std::log10(std::max(1e-13, alias ? all - f0 - harm : harm) / f0);
        };
        const double bl = lines(true, 440, false), bk = lines(false, 440, false);
        CHECK(bl > bk + 6 && bl < -28, "harmonics: blue %.0f dB, black %.0f dB", bl, bk);
        const double al = std::max({ lines(true, 5000, true), lines(true, 9000, true), lines(true, 11000, true) });
        CHECK(al < -75, "no aliasing at 5, 9 and 11 kHz (%.0f dB)", al);
        Params c; c.softOn = false; Params q = c; q.calDb = 14;
        std::vector<float> quiet(x.size()); for (size_t i = 0; i < x.size(); ++i) quiet[i] = 0.1995f * x[i];
        CHECK(std::fabs(run(quiet, q).maxGr - run(x, c).maxGr) < 0.5f, "CALER: a voice 14 dB lower is compressed the same");
        // stereo: linked keeps the image, unlinked treats each side alone
        std::vector<float> z(x.size(), 0.0f);
        Engine e; e.prepare(sr, 1024); Params sp; sp.softOn = false; sp.autoGain = false; sp.inputDb = 15;
        for (bool link : { true, false }) {
            e.reset(); sp.link = link;
            std::vector<float> L = st, R(st.size()); for (size_t i = 0; i < R.size(); ++i) R[i] = 0.25f * st[i];
            for (size_t i = 0; i + 512 <= L.size(); i += 512) { const float* in[2] = { L.data() + i, R.data() + i }; float* ou[2] = { L.data() + i, R.data() + i }; e.process(in, 2, ou, 2, 512, sp); }
            const float diff = rms(L, 1.5, 1.9) - rms(R, 1.5, 1.9);
            CHECK(link ? std::fabs(diff - 12.04f) < 0.3f : diff < 8.0f, link ? "stereo link: the image does not move (%.1f dB)" : "unlinked: each side on its own (%.1f dB)", diff);
        }
    }
    std::printf("[micros]\n");
    for (int m = 0; m < comp::kMics; ++m) {
        Params p; p.compOn = false; p.softOn = false; p.micOn = true; p.mic = m;
        std::vector<float> imp(65536, 0.0f); imp[1000] = 0.01f;
        const auto y = run(imp, p).l;
        float worst = 0, lo = 0, hi = 0;
        for (float hz : { 80.0f, 200.0f, 1000.0f, 3000.0f, 5000.0f, 8000.0f, 12000.0f }) {
            double c = 0, q = 0;
            for (size_t i = 0; i < y.size(); ++i) { const double w = 2 * 3.14159265358979 * hz * (double) i / sr; c += y[i] * std::cos(w); q += y[i] * std::sin(w); }
            const float d = 20.0f * (float) std::log10(std::sqrt(c * c + q * q) / 0.01), w = comp::micCurveDb(p, hz, (float) sr);
            worst = std::max(worst, std::fabs(d - w));
            if (hz == 80.0f) lo = w;
            if (hz == 12000.0f) hi = w;
        }
        CHECK(worst < 0.35f, "%-22s 80 Hz %+.1f dB, 12 kHz %+.1f dB (as drawn within %.2f dB)", comp::mics[m].name, lo, hi, worst);
    }
    std::printf("[micro de l'utilisateur]\n");
    {
        // a studio-balanced buzz, then the same through a cheap harsh microphone and a dull one
        auto measure = [](const std::vector<float>& v, float* d, float& secs) {
            Engine e; e.prepare(sr, 256); e.learn = true; Params p;
            std::vector<float> l(256), r(256);
            for (size_t i = 0; i + 256 <= v.size(); i += 256) { const float* in[1] = { &v[i] }; float* o[2] = { l.data(), r.data() }; e.process(in, 1, o, 2, 256, p); }
            for (size_t b = 0; b < 5; ++b) d[b] = e.learnDb[b].load();
            secs = e.learnSeconds.load();
        };
        std::vector<float> voice((size_t) (4 * sr));
        for (size_t i = 0; i < voice.size(); ++i) {
            const double t = (double) i / sr;
            double v = 0;
            for (int h = 1; h * 150.0 < 15000; ++h) v += std::pow(10.0, -(h * 150.0 < 1000 ? 2.0 * std::log2(h) : 6.5 * std::log2(h * 0.15) + 5.5) / 20.0) * std::sin(2 * 3.14159265358979 * 150.0 * h * t + h * h);
            voice[i] = std::fmod(t, 1.0) < 0.8 ? 0.03f * (float) v : 0.0f;
        }
        auto through = [&](float air, float pres, float low) {
            dees::Svf a, b, c; auto y = voice;
            const auto ca = dees::Svf::highShelf(7000, 0.7f, air, (float) sr), cb = dees::Svf::bell(3500, 0.7f, pres, (float) sr), cc = dees::Svf::bell(120, 0.6f, low, (float) sr);
            for (auto& q : y) q = c.process(b.process(a.process(q, ca), cb), cc);
            return y;
        };
        struct Case { const char* name; float air, pres, low; comp::Verdict v; };
        for (auto q : { Case { "good microphone", 0, 0, 0, comp::Balanced }, Case { "cheap and shrill", 12, 8, -3, comp::TooBright }, Case { "dull", -22, -10, 0, comp::Dull }, Case { "boomy", 0, 0, 13, comp::Boomy } }) {
            float d[5], corr[4], secs;
            measure(through(q.air, q.pres, q.low), d, secs);
            const auto v = comp::micCorrection(d, corr);
            CHECK(v == q.v && secs > 2.5f && secs < 3.4f, "%s: %+.1f %+.1f %+.1f %+.1f dB (low, mud, presence, air; %.1f s of voice; verdict %d)", q.name, corr[0], corr[1], corr[2], corr[3], secs, (int) v);
        }
    }
    std::printf("[adoucisseur]\n");
    {
        Params p = modern(), q = p, f = p; p.soft = 0; f.soft = 1.0f;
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
