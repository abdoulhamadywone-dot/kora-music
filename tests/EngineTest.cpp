// Koddé e Kossam — engine tests: what the singer and the producer will hear.
//   kossam_tests [out-folder] [voice.wav]
// With a voice recording (WAV, 16-bit or float), every check also runs on it; without, a
// synthetic singer is used. Renders are written to out-folder to be listened to.
#include "../src/dsp/Engine.h"
#include <algorithm>
#include <chrono>
#include <complex>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace kossam;
using koravox::PitchDetector;

static int failures = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); std::printf("  %s ", ok_ ? "ok:  " : "FAIL:"); std::printf(__VA_ARGS__); std::printf("\n"); if (!ok_) ++failures; } while (0)

static const double sr = 48000.0;

// ---------------------------------------------------------------- WAV
static std::vector<float> readWav(const std::string& path, int& rate) {
    std::vector<float> out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    std::vector<uint8_t> d;
    uint8_t buf[65536];
    size_t r;
    while ((r = std::fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + r);
    std::fclose(f);
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) != 0) return out;
    size_t pos = 12;
    int ch = 1, bits = 16, fmt = 1;
    while (pos + 8 <= d.size()) {
        uint32_t len; std::memcpy(&len, &d[pos + 4], 4);
        if (std::memcmp(&d[pos], "fmt ", 4) == 0) {
            uint16_t v; std::memcpy(&v, &d[pos + 8], 2); fmt = v;
            std::memcpy(&v, &d[pos + 10], 2); ch = v;
            uint32_t s; std::memcpy(&s, &d[pos + 12], 4); rate = (int) s;
            std::memcpy(&v, &d[pos + 22], 2); bits = v;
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

// ---------------------------------------------------------------- a synthetic singer
static std::vector<float> singer(double seconds, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> nd(0, 1);
    const size_t n = (size_t) (seconds * sr);
    std::vector<float> x(n, 0.0f);
    const float notes[] = { 57, 59, 60, 62, 60, 59, 57, 55 };
    double ph = 0;
    float fz[3][2] = {};
    for (size_t i = 0; i < n; ++i) {
        const double t = (double) i / sr;
        const int ni = (int) (t / 0.75) % 8;
        const double inNote = std::fmod(t, 0.75);
        const bool gap = inNote > 0.68;
        const double midi = notes[ni] + 0.25 * std::sin(2 * 3.14159 * 5.3 * t) * std::min(1.0, inNote / 0.3);
        const double f0 = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
        ph += f0 / sr; if (ph >= 1) ph -= 1;
        double g = 0;
        for (int h = 1; h <= 40 && h * f0 < 0.45 * sr; ++h) g += std::sin(2 * 3.14159265 * h * ph) / (h * std::sqrt((double) h));
        float s = gap ? 0.004f * nd(rng) : (float) (0.25 * g) + 0.003f * nd(rng);
        // three formants (an "a")
        static const float F[3] = { 750, 1200, 2600 }, B[3] = { 90, 110, 160 }, A[3] = { 1.0f, 0.7f, 0.35f };
        float y = 0;
        for (int k = 0; k < 3; ++k) {
            const float r = std::exp(-3.14159f * B[k] / (float) sr), c = 2 * r * std::cos(2 * 3.14159f * F[k] / (float) sr);
            const float v = (1 - r) * s + c * fz[k][0] - r * r * fz[k][1];
            fz[k][1] = fz[k][0]; fz[k][0] = v;
            y += A[k] * v;
        }
        x[i] = y * 1.5f;
    }
    return x;
}

// ---------------------------------------------------------------- helpers
struct Out { std::vector<float> l, r; int latency = 0; };

static Out run(const std::vector<float>& in, const EngineParams& p, int block = 256,
               const std::vector<int>& midi = {}) {
    Engine e;
    e.prepare(sr, block);
    Out o;
    o.latency = e.getLatencySamples();
    o.l.assign(in.size(), 0.0f); o.r.assign(in.size(), 0.0f);
    size_t pos = 0;
    int b = 0;
    while (pos < in.size()) {
        const int n = (int) std::min<size_t>((size_t) (block > 0 ? block : (37 + (b * 97) % 900)), in.size() - pos);
        const float* ins[1] = { in.data() + pos };
        float* outs[2] = { o.l.data() + pos, o.r.data() + pos };
        EngineParams q = p;
        q.ppqAtBlock = (double) pos / sr * q.bpm / 60.0;
        e.process(ins, 1, outs, 2, n, q, midi.data(), (int) midi.size());
        pos += (size_t) n; ++b;
    }
    // align with the input
    for (auto* v : { &o.l, &o.r }) {
        std::vector<float> a(in.size(), 0.0f);
        for (size_t i = 0; i + (size_t) o.latency < in.size(); ++i) a[i] = (*v)[i + (size_t) o.latency];
        *v = a;
    }
    return o;
}

static std::vector<float> mono(const Out& o) {
    std::vector<float> m(o.l.size());
    for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (o.l[i] + o.r[i]);
    return m;
}

// pitch track (MIDI per 10 ms, 0 = unvoiced); the detector keeps a short history, so it is read
// as the signal goes
static std::vector<float> track(const std::vector<float>& x) {
    PitchDetector d;
    d.prepare(sr);
    std::vector<float> t(x.size() / 480 + 1, 0.0f);
    const int lag = d.maxLagSamples();
    int64_t next = 0;
    for (size_t i = 0; i < x.size(); i += 480) {
        const int n = (int) std::min<size_t>(480, x.size() - i);
        d.push(x.data() + i, n);
        while (next * 480 + lag <= d.time()) {
            auto f = d.frameAt(next * 480);
            t[(size_t) next] = f.voiced && f.clarity > 0.8f ? f.midi : 0.0f;
            ++next;
        }
    }
    return t;
}

// median difference (semitones) between two tracks where both are voiced
static float medianDiff(const std::vector<float>& a, const std::vector<float>& b, int* count = nullptr) {
    std::vector<float> d;
    for (size_t i = 5; i < std::min(a.size(), b.size()); ++i)
        if (a[i] > 0 && b[i] > 0) d.push_back(a[i] - b[i]);
    if (count) *count = (int) d.size();
    if (d.empty()) return 99.0f;
    std::sort(d.begin(), d.end());
    return d[d.size() / 2];
}
static float fracWithin(const std::vector<float>& a, const std::vector<float>& b, float off, float tol) {
    int n = 0, ok = 0;
    for (size_t i = 5; i < std::min(a.size(), b.size()); ++i)
        if (a[i] > 0 && b[i] > 0) { ++n; if (std::fabs(a[i] - b[i] - off) < tol) ++ok; }
    return n ? (float) ok / (float) n : 0.0f;
}
static float rmsDb(const std::vector<float>& x) {
    double s = 0; for (float v : x) s += (double) v * v;
    return 10.0f * (float) std::log10(s / std::max<size_t>(1, x.size()) + 1e-20);
}
static bool finite(const Out& o) {
    for (size_t i = 0; i < o.l.size(); ++i) if (!std::isfinite(o.l[i]) || !std::isfinite(o.r[i])) return false;
    return true;
}
static float peak(const Out& o) {
    float p = 0; for (size_t i = 0; i < o.l.size(); ++i) p = std::max(p, std::max(std::fabs(o.l[i]), std::fabs(o.r[i])));
    return p;
}
// spectral centroid (Hz), radix-2 FFT on 2048-sample frames
static float centroid(const std::vector<float>& x) {
    const int N = 2048;
    double num = 0, den = 0;
    std::vector<std::complex<double>> a(N);
    for (size_t s = 0; s + N < x.size(); s += N) {
        for (int i = 0; i < N; ++i) a[(size_t) i] = x[s + (size_t) i] * (0.5 - 0.5 * std::cos(2 * 3.14159265 * i / N));
        for (int i = 1, j = 0; i < N; ++i) { int bit = N >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[(size_t) i], a[(size_t) j]); }
        for (int len = 2; len <= N; len <<= 1) {
            const std::complex<double> wl(std::cos(-2 * 3.14159265 / len), std::sin(-2 * 3.14159265 / len));
            for (int i = 0; i < N; i += len) { std::complex<double> w(1); for (int j = 0; j < len / 2; ++j) { auto u = a[(size_t) (i + j)], v = a[(size_t) (i + j + len / 2)] * w; a[(size_t) (i + j)] = u + v; a[(size_t) (i + j + len / 2)] = u - v; w *= wl; } }
        }
        for (int k = 1; k < N / 2; ++k) { const double p = std::norm(a[(size_t) k]), f = k * sr / N; num += p * f; den += p; }
    }
    return (float) (num / std::max(den, 1e-20));
}

static void suite(const std::string& name, const std::vector<float>& voice, const std::string& outDir) {
    std::printf("\n=== %s (%.1f s) ===\n", name.c_str(), voice.size() / sr);
    const auto tIn = track(voice);
    auto save = [&](const std::string& f, const Out& o) {
        if (!outDir.empty()) writeWav(outDir + "/" + name + "_" + f + ".wav", o.l, o.r);
    };
    if (!outDir.empty()) writeWav(outDir + "/" + name + "_input.wav", voice, voice);

    std::printf("[neutral]\n");
    {
        EngineParams p;
        Out o = run(voice, p);
        double e = 0, s = 0;
        for (size_t i = 4800; i + 4800 < voice.size(); ++i) { const double d = o.l[i] - voice[i]; e += d * d; s += (double) voice[i] * voice[i]; }
        std::printf("  latency %d samples (%.1f ms)\n", o.latency, 1000.0 * o.latency / sr);
        CHECK(o.latency > 0 && o.latency < (int) (0.08 * sr), "latency reported, under 80 ms");
        CHECK(10 * std::log10(e / s) < -25.0, "pitch 0 / formant 0: the voice comes out unchanged (error %.1f dB)", 10 * std::log10(e / s));
        p.mix = 0.0f;
        Out d = run(voice, p);
        double e2 = 0;
        for (size_t i = 4800; i + 4800 < voice.size(); ++i) { const double dd = d.l[i] - voice[i]; e2 += dd * dd; }
        CHECK(10 * std::log10(e2 / s + 1e-30) < -80.0, "mix 0 %%: exactly the dry voice, in time");
    }
    std::printf("[hauteur]\n");
    for (float st : { 7.0f, -5.0f, 12.0f, -12.0f }) {
        EngineParams p; p.pitch = st;
        Out o = run(voice, p);
        const auto t = track(mono(o));
        int n = 0;
        const float md = medianDiff(t, tIn, &n);
        CHECK(std::fabs(md - st) < 0.15f && fracWithin(t, tIn, st, 0.35f) > 0.85f,
              "pitch %+.0f: the voice moves %+.2f st (%.0f %% of frames within 35 cents)", st, md, 100 * fracWithin(t, tIn, st, 0.35f));
        CHECK(std::fabs(rmsDb(mono(o)) - rmsDb(voice)) < (std::fabs(st) >= 12.0f ? 5.0f : 3.0f), "  level kept (%+.1f dB)", rmsDb(mono(o)) - rmsDb(voice));
        if (st == 7.0f) save("pitch+7", o);
        if (st == -12.0f) save("pitch-12", o);
    }
    std::printf("[formant]\n");
    {
        const float c0 = centroid(voice);
        for (float fs : { 5.0f, -5.0f }) {
            EngineParams p; p.formant = fs;
            Out o = run(voice, p);
            const auto t = track(mono(o));
            const float md = medianDiff(t, tIn);
            const float c = centroid(mono(o));
            CHECK(std::fabs(md) < 0.1f, "formant %+.0f: the pitch does not move (%+.2f st)", fs, md);
            CHECK(fs > 0 ? c > c0 * 1.12f : c < c0 / 1.12f, "  the timbre moves %s (centroid %.0f -> %.0f Hz)", fs > 0 ? "up" : "down", c0, c);
            save(fs > 0 ? "formant+5" : "formant-5", o);
        }
        EngineParams p; p.pitch = -7; p.formant = 4;
        Out o = run(voice, p);
        CHECK(std::fabs(medianDiff(track(mono(o)), tIn) + 7.0f) < 0.15f, "pitch -7 with formant +4: pitch -7 (%+.2f)", medianDiff(track(mono(o)), tIn));
        save("pitch-7_formant+4", o);
    }
    std::printf("[flatten]\n");
    {
        EngineParams p; p.flatten = true; p.flattenNote = 50.0f;    // D3
        Out o = run(voice, p);
        const auto t = track(mono(o));
        int n = 0, ok = 0;
        for (float v : t) if (v > 0) { ++n; if (std::fabs(v - 50.0f) < 0.3f) ++ok; }
        CHECK(n > 0 && ok > 0.85 * n, "Flatten D3: %.0f %% of the sung frames on D3 (robot)", n ? 100.0 * ok / n : 0.0);
        save("flatten_D3", o);
        p.pitch = 5.0f;
        Out o2 = run(voice, p);
        const auto t2 = track(mono(o2));
        n = ok = 0;
        for (float v : t2) if (v > 0) { ++n; if (std::fabs(v - 55.0f) < 0.3f) ++ok; }
        CHECK(n > 0 && ok > 0.85 * n, "Flatten D3 + pitch +5: on G3 (%.0f %%)", n ? 100.0 * ok / n : 0.0);
    }
    std::printf("[modulators]\n");
    {
        EngineParams p;
        p.flatten = true; p.flattenNote = 55.0f;
        p.m1.on = true; p.m1.shape = ModShape::Square; p.m1.rateHz = 1.0f; p.m1.target = ModTarget::Pitch; p.m1.depth = 5.0f / 12.0f;
        Out o = run(voice, p);
        const auto t = track(mono(o));
        int hi = 0, lo = 0, n = 0;
        for (float v : t) if (v > 0) { ++n; if (std::fabs(v - 60.0f) < 0.35f) ++hi; if (std::fabs(v - 50.0f) < 0.35f) ++lo; }
        CHECK(n > 0 && hi > 0.3 * n && lo > 0.3 * n, "M1 square 1 Hz +-5 st on Flatten G3: C4 %.0f %% / D3 %.0f %% of the frames", 100.0 * hi / std::max(1, n), 100.0 * lo / std::max(1, n));
        save("m1_square", o);
        // a sequence: 4 steps, synced to 1/4 notes at 120 bpm
        EngineParams q;
        q.flatten = true; q.flattenNote = 55.0f;
        q.m2.on = true; q.m2.shape = ModShape::Sequence; q.m2.sync = true; q.m2.division = 2;  // 1 bar per cycle
        q.m2.steps = 4; q.m2.seq = { 0.0f, 0.25f, 7.0f / 12.0f, 1.0f };
        q.m2.target = ModTarget::Pitch; q.m2.depth = 1.0f;
        Out s = run(voice, q);
        const auto ts = track(mono(s));
        int hits[4] = {}, m = 0;
        for (float v : ts) if (v > 0) { ++m; for (int k = 0; k < 4; ++k) if (std::fabs(v - (55.0f + 12.0f * q.m2.seq[(size_t) k])) < 0.35f) ++hits[k]; }
        CHECK(m > 0 && hits[0] > 0.1 * m && hits[1] > 0.1 * m && hits[2] > 0.1 * m && hits[3] > 0.1 * m,
              "M2 sequence G3 / C4 / D4 / G4 on the beats: %d / %d / %d / %d frames", hits[0], hits[1], hits[2], hits[3]);
        save("m2_sequence", s);
        // AM on the formant: louder = brighter
        EngineParams a; a.am.on = true; a.am.target = ModTarget::Formant; a.am.depth = 0.5f; a.am.sensitivity = 12.0f;
        Out ao = run(voice, a);
        CHECK(centroid(mono(ao)) > centroid(voice) * 1.05f, "AM on the formant: the voice brightens with its level");
        // block size never changes the modulations
        Out b1 = run(voice, p, 64), b2 = run(voice, p, -1);
        double diff = 0;
        for (size_t i = 0; i < b1.l.size(); ++i) diff = std::max(diff, (double) std::fabs(b1.l[i] - b2.l[i]));
        CHECK(diff < 1e-4, "same result with 64-sample blocks and random block sizes (max diff %.2g)", diff);
    }
    std::printf("[vocodeur / talkbox]\n");
    {
        for (int type = 0; type < 2; ++type) {
            EngineParams p; p.voiceOn = false; p.vocOn = true; p.vocType = (VocType) type; p.vocSource = VocSource::Midi;
            Out o = run(voice, p, 256, { 48 });
            const auto t = track(mono(o));
            int n = 0, ok = 0;
            for (size_t i = 0; i < std::min(t.size(), tIn.size()); ++i) if (tIn[i] > 0 && t[i] > 0) { ++n; if (std::fabs(t[i] - 48.0f) < 0.4f) ++ok; }
            CHECK(finite(o) && n > 0 && ok > (type == 0 ? 0.8 : 0.72) * n, "%s, MIDI C3: the sung parts play C3 (%.0f %%)", type == 0 ? "Talkbox" : "Vocodeur", n ? 100.0 * ok / n : 0.0);
            const float lv = rmsDb(mono(o)) - rmsDb(voice);
            CHECK(lv > -9.0f && lv < 6.0f, "  level close to the voice (%+.1f dB)", lv);
            // silent between the phrases (the voice opens the mouth)
            double sOn = 0, sOff = 0; int nOn = 0, nOff = 0;
            const auto m = mono(o);
            for (size_t i = 0; i < tIn.size(); ++i) {
                double e = 0; for (size_t j = i * 480; j < std::min(m.size(), i * 480 + 480); ++j) e += (double) m[j] * m[j];
                double ev = 0; for (size_t j = i * 480; j < std::min(voice.size(), i * 480 + 480); ++j) ev += (double) voice[j] * voice[j];
                if (ev / 480 < 1e-7) { sOff += e; ++nOff; } else if (tIn[i] > 0) { sOn += e; ++nOn; }
            }
            if (nOff > 3) CHECK(10 * std::log10((sOff / nOff + 1e-20) / (sOn / std::max(1, nOn) + 1e-20)) < -30.0, "  silent when the voice is silent");
            save(type == 0 ? "talkbox_C3" : "vocoder_C3", o);
        }
        EngineParams p; p.voiceOn = false; p.vocOn = true; p.vocSource = VocSource::Chord; p.vocChord = ChoirChord::Major;
        Out o = run(voice, p);
        CHECK(finite(o) && rmsDb(mono(o)) > rmsDb(voice) - 12.0f, "Talkbox on the voice, major chord: plays (%.1f dB)", rmsDb(mono(o)) - rmsDb(voice));
        save("talkbox_chord", o);
    }
    std::printf("[foule]\n");
    {
        EngineParams p; p.choirOn = true; p.choirChord = ChoirChord::Major; p.choirSingers = 32; p.voiceOn = false;
        Out o = run(voice, p);
        double lr = 0, ll = 0, rr = 0;
        for (size_t i = 0; i < o.l.size(); ++i) { lr += (double) o.l[i] * o.r[i]; ll += (double) o.l[i] * o.l[i]; rr += (double) o.r[i] * o.r[i]; }
        const double corr = lr / std::sqrt(ll * rr + 1e-20);
        CHECK(finite(o) && corr < 0.8, "32 singers, major chord (crowd alone): wide stereo (L/R correlation %.2f)", corr);
        CHECK(peak(o) < 1.0f, "  no clipping (peak %.2f)", peak(o));
        save("crowd_major32", o);
        p.choirChord = ChoirChord::Octaves;
        Out o2 = run(voice, p);
        CHECK(finite(o2) && rmsDb(mono(o2)) > rmsDb(voice) - 12.0f, "crowd alone, octaves: plays (%.1f dB)", rmsDb(mono(o2)) - rmsDb(voice));
        save("crowd_octaves", o2);
    }
    std::printf("[cpu]\n");
    {
        EngineParams p; p.pitch = 3; p.formant = -2; p.m1.on = true; p.m1.depth = 0.1f;
        p.choirOn = true; p.choirSingers = 32; p.vocOn = true; p.am.on = true; p.am.depth = 0.2f;
        const auto t0 = std::chrono::steady_clock::now();
        Out o = run(voice, p, 256, { 48, 52, 55 });
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double load = 100.0 * secs / (voice.size() / sr);
        CHECK(finite(o) && load < 25.0, "everything on (32 singers + talkbox chord + modulators): %.1f %% of one core", load);
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string outDir = argc > 1 ? argv[1] : "";
    suite("synth", singer(9.0, 7), outDir);
    if (argc > 2) {
        int rate = 0;
        auto v = readWav(argv[2], rate);
        if (!v.empty() && rate == (int) sr) suite("voice", v, outDir);
        else std::printf("\n(voice file not read or not at 48 kHz: %s)\n", argv[2]);
    }
    std::printf(failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
