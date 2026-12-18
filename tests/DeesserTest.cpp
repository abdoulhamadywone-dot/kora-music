// Diagnostic Musique Deesser — DSP tests (developer / CI tool, not shipped).
//
// A synthetic singer: vowels (a, e, i) between hisses ("s", "ch", "t"). Checks that the hisses go down,
// that the vowels keep their highs (the voice is not muffled), that nothing changes when everything
// is off, that the level of the input does not change the result, that Clarté adds air on the vowels
// but not on the hisses, that REDEESSER brings back a hard band, and the CPU.
//
//   deesser_tests [output folder] [voice.wav]
#include "../src/dsp/Deesser.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace dees;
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
struct Out { std::vector<float> l, r; int latency = 0; };
static Out run(const std::vector<float>& in, const Params& p, int block = 256) {
    Engine e;
    e.prepare(sr, 512);
    Out o; o.latency = e.latencySamples();
    o.l.assign(in.size(), 0.0f); o.r.assign(in.size(), 0.0f);
    std::vector<float> rIn = in;
    size_t pos = 0; int b = 0;
    while (pos < in.size()) {
        const int n = (int) std::min<size_t>((size_t) (block > 0 ? block : (1 + (b * 97) % 700)), in.size() - pos);
        const float* ins[2] = { in.data() + pos, rIn.data() + pos };
        float* outs[2] = { o.l.data() + pos, o.r.data() + pos };
        e.process(ins, 2, outs, 2, n, p);
        pos += (size_t) n; ++b;
    }
    for (auto* v : { &o.l, &o.r }) {
        std::vector<float> a(in.size(), 0.0f);
        for (size_t i = 0; i + (size_t) o.latency < in.size(); ++i) a[i] = (*v)[i + (size_t) o.latency];
        *v = a;
    }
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
static float levelDb(const std::vector<float>& x, const std::vector<Seg>& segs, bool hiss) {
    double e = 0; size_t n = 0;
    for (const auto& s : segs) if (s.hiss == hiss) for (size_t i = s.a; i < s.b && i < x.size(); ++i) { e += (double) x[i] * x[i]; ++n; }
    return 10.0f * (float) std::log10(e / std::max<size_t>(n, 1) + 1e-20);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string outDir = argc > 1 ? argv[1] : "";
    const Take take = makeTake(0.5f);
    const auto& x = take.x;
    auto save = [&](const std::string& name, const std::vector<float>& l, const std::vector<float>& r) {
        if (!outDir.empty()) writeWav(outDir + "/" + name + ".wav", l, r);
    };
    save("synth_input", x, x);
    const float sIn = bandDb(x, take.segs, true, 4000, 12000), vIn = bandDb(x, take.segs, false, 4000, 12000);
    const float vAirIn = bandDb(x, take.segs, false, 9000, 16000), sAirIn = bandDb(x, take.segs, true, 9000, 16000);
    std::printf("[signal] hisses 4-12 kHz %.1f dB, vowels 4-12 kHz %.1f dB\n", sIn, vIn);

    std::printf("[neutre]\n");
    {
        Params p; p.deessOn = false; p.redeessOn = false; p.clarity = 0;
        Out o = run(x, p);
        float err = 0;
        for (size_t i = 0; i + (size_t) o.latency < x.size(); ++i) err = std::max(err, std::fabs(o.l[i] - x[i]));
        CHECK(err < 1.0e-6f, "everything off: the sound comes out untouched (max difference %.1e)", err);
        CHECK(o.latency > 0 && o.latency < (int) (0.004 * sr), "latency %d samples (%.1f ms): play and stop stay immediate", o.latency, 1000.0 * o.latency / sr);
    }
    std::printf("[deesser]\n");
    float defaultCut = 0;
    {
        Params p;   // default: Sifflantes 50 %, Douceur 40 %
        Out o = run(x, p);
        defaultCut = sIn - bandDb(o.l, take.segs, true, 4000, 12000);
        const float vowelHf = bandDb(o.l, take.segs, false, 4000, 12000) - vIn;
        const float vowelLvl = levelDb(o.l, take.segs, false) - levelDb(x, take.segs, false);
        CHECK(defaultCut > 4.0f, "default: the hisses go down by %.1f dB", defaultCut);
        CHECK(vowelHf > -1.0f, "  the vowels keep their highs (%+.2f dB at 4-12 kHz): the voice is not muffled", vowelHf);
        CHECK(std::fabs(vowelLvl) < 0.5f, "  the vowels keep their level (%+.2f dB)", vowelLvl);
        save("synth_default", o.l, o.r);
        p.amount = 1.0f;
        Out o2 = run(x, p);
        const float cut2 = sIn - bandDb(o2.l, take.segs, true, 4000, 12000);
        const float vowelHf2 = bandDb(o2.l, take.segs, false, 4000, 12000) - vIn;
        CHECK(cut2 > 7.0f && cut2 > defaultCut, "Sifflantes 100 %%: the hisses go down by %.1f dB", cut2);
        CHECK(vowelHf2 > -1.5f, "  the vowels still keep their highs (%+.2f dB)", vowelHf2);
        save("synth_full", o2.l, o2.r);
        // the same take 24 dB quieter: the same work
        Take quiet = makeTake(0.5f * 0.063f);
        Params q;
        Out oq = run(quiet.x, q);
        const float cutQ = bandDb(quiet.x, quiet.segs, true, 4000, 12000) - bandDb(oq.l, quiet.segs, true, 4000, 12000);
        CHECK(std::fabs(cutQ - defaultCut) < 1.5f, "24 dB quieter, the same cut (%.1f dB against %.1f dB): no threshold to set", cutQ, defaultCut);
        // listen: only what is taken away
        Params lp; lp.listen = true;
        Out ol = run(x, lp);
        double e = 0;
        for (size_t i = 0; i + (size_t) o.latency < x.size(); ++i) { const double d = (double) ol.l[i] - ((double) x[i] - o.l[i]); e = std::max(e, std::fabs(d)); }
        CHECK(e < 1.0e-5, "Écoute plays exactly what is taken away (difference %.1e)", e);
        // block sizes
        Out ob = run(x, p, 0), oc = run(x, p, 64);
        float diff = 0;
        for (size_t i = 0; i < x.size(); ++i) diff = std::max(diff, std::fabs(ob.l[i] - oc.l[i]));
        CHECK(diff < 1.0e-6f, "same result whatever the host's block size (max difference %.1e)", diff);
    }
    std::printf("[clarté]\n");
    {
        Params p; p.clarity = 1.0f;
        Params p0;
        Out o = run(x, p), o0 = run(x, p0);
        const float vAir = bandDb(o.l, take.segs, false, 9000, 16000) - bandDb(o0.l, take.segs, false, 9000, 16000);
        const float sAir = bandDb(o.l, take.segs, true, 9000, 16000) - bandDb(o0.l, take.segs, true, 9000, 16000);
        CHECK(vAir > 2.0f, "Clarté 100 %%: air on the vowels (%+.1f dB at 9-16 kHz)", vAir);
        CHECK(sAir < 1.0f, "  but not on the hisses (%+.1f dB): the sharpness does not come back", sAir);
        (void) vAirIn; (void) sAirIn;
        save("synth_clarte", o.l, o.r);
    }
    std::printf("[redeesser]\n");
    {
        Take hard = makeTake(0.5f, true);
        Params off; off.deessOn = false; off.redeessOn = false;
        Params on; on.deessOn = false; on.softness = 1.0f;
        Out a = run(hard.x, off), b = run(hard.x, on);
        // the moments of the ring (every 750 ms, 60 ms long, on the vowels)
        std::vector<Seg> rings;
        for (const auto& sg : hard.segs) if (!sg.hiss)
            for (size_t k = 0; k * (size_t) (0.75 * sr) < sg.b; ++k) {
                const size_t a0 = k * (size_t) (0.75 * sr) + (size_t) (0.008 * sr), b0 = k * (size_t) (0.75 * sr) + (size_t) (0.06 * sr);
                if (a0 >= sg.a && b0 <= sg.b) rings.push_back({ a0, b0, false });
            }
        const float ring = bandDb(a.l, rings, false, 3600, 4400) - bandDb(b.l, rings, false, 3600, 4400);
        const float body = bandDb(a.l, hard.segs, false, 300, 1500) - bandDb(b.l, hard.segs, false, 300, 1500);
        CHECK(ring > 2.5f, "Douceur 100 %%: a hard ring at 4 kHz is brought back by %.1f dB while it rings", ring);
        CHECK(std::fabs(body) < 0.3f, "  the body of the voice does not move (%+.2f dB)", -body);
        save("synth_redeesser", b.l, b.r);
    }
    std::printf("[robustesse]\n");
    {
        std::vector<float> s(48000, 0.0f), dc(48000, 0.5f), loud(48000);
        std::mt19937 rng(3); std::uniform_real_distribution<float> u(-1, 1);
        for (auto& v : loud) v = u(rng);
        Params p; p.amount = 1; p.softness = 1; p.clarity = 1;
        bool fin = true;
        for (auto* v : { &s, &dc, &loud }) { Out o = run(*v, p); for (float y : o.l) if (!std::isfinite(y) || std::fabs(y) > 4.0f) fin = false; }
        CHECK(fin, "silence, DC, full-scale noise: no NaN, no blow-up");
    }
    std::printf("[cpu]\n");
    {
        Params p; p.clarity = 0.5f;
        const auto t0 = std::chrono::steady_clock::now();
        Out o = run(x, p);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double load = 100.0 * secs / (x.size() / sr);
        CHECK(load < 5.0, "stereo, everything on: %.2f %% of one core", load);
    }
    if (argc > 2) {
        int rate = 0;
        auto v = readWav(argv[2], rate);
        if (!v.empty() && rate == (int) sr) {
            std::printf("\n=== voice (%.1f s) ===\n", v.size() / sr);
            std::vector<Seg> all = { { 0, v.size(), false } };
            Params p;
            Out o = run(v, p);
            bool fin = true; for (float y : o.l) if (!std::isfinite(y)) fin = false;
            const float hf = bandDb(o.l, all, false, 4000, 12000) - bandDb(v, all, false, 4000, 12000);
            const float lvl = levelDb(o.l, all, false) - levelDb(v, all, false);
            CHECK(fin && std::fabs(lvl) < 1.0f, "default on the voice: level %+.2f dB, highs 4-12 kHz %+.2f dB", lvl, hf);
            // 10 ms frames of the take sorted by how much hiss they hold (highs against the body)
            {
                std::vector<Seg> fr;
                std::vector<std::pair<float, size_t>> score;
                const size_t F = 480;
                for (size_t a = 0; a + F < v.size(); a += F) {
                    std::vector<Seg> one = { { a, a + F, false } };
                    const float lv = levelDb(v, one, false);
                    if (lv < -50.0f) continue;
                    score.push_back({ bandDb(std::vector<float>(v.begin() + (long) a, v.begin() + (long) (a + F)), { { 0, F, false } }, false, 4000, 12000)
                                      - bandDb(std::vector<float>(v.begin() + (long) a, v.begin() + (long) (a + F)), { { 0, F, false } }, false, 300, 3000), a });
                }
                std::sort(score.begin(), score.end());
                std::vector<Seg> sung, hisses;
                for (size_t k = 0; k < score.size(); ++k) {
                    if (k < score.size() * 6 / 10) sung.push_back({ score[k].second, score[k].second + F, false });
                    else if (k >= score.size() * 92 / 100) hisses.push_back({ score[k].second, score[k].second + F, false });
                }
                const float sungHf = bandDb(o.l, sung, false, 4000, 12000) - bandDb(v, sung, false, 4000, 12000);
                const float hissHf = bandDb(o.l, hisses, false, 4000, 12000) - bandDb(v, hisses, false, 4000, 12000);
                CHECK(sungHf > -1.5f, "  the sung parts keep their highs (%+.2f dB)", sungHf);
                CHECK(hissHf < sungHf - 1.0f, "  the hissing moments go down more (%+.2f dB)", hissHf);
            }
            save("voice_input", v, v);
            save("voice_default", o.l, o.r);
            Params c; c.clarity = 0.6f; c.amount = 0.7f;
            Out oc = run(v, c);
            save("voice_sifflantes70_clarte60", oc.l, oc.r);
            Params l; l.listen = true; l.amount = 0.7f;
            Out ol = run(v, l);
            save("voice_ecoute", ol.l, ol.r);
        } else std::printf("\n(voice file not read or not at 48 kHz: %s)\n", argv[2]);
    }
    std::printf(failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
