// Diagnostic Musique Denoise — helpers shared by the offline tests and the render tool
#pragma once
#define _USE_MATH_DEFINES
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace tu {

struct Biquad {
    enum Type { LowPass, HighPass, BandPass, Peak };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(Type t, double f, double q, double gainDb, double sr) {
        const double A = std::pow(10.0, gainDb / 40.0), w = 2 * M_PI * f / sr;
        const double cw = std::cos(w), sw = std::sin(w), al = sw / (2 * q);
        double B0, B1, B2, A0, A1, A2;
        switch (t) {
            case LowPass:  B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = (1 - cw) / 2; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
            case HighPass: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
            case BandPass: B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
            default:       B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A; break;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    float process(float x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

inline double dbToAmp(double db) { return std::pow(10.0, db / 20.0); }
inline double ampToDb(double a) { return 20.0 * std::log10(std::max(a, 1e-15)); }
inline double powToDb(double p) { return 10.0 * std::log10(std::max(p, 1e-30)); }

struct Phrase { double start, length, midi; };

// Synthetic singer: harmonic source through vowel formants, vibrato, breath, a consonant
// burst at each phrase start. `voiced` marks where the singer sings.
// Each phrase is a sequence of notes is a sequence of notes (1 per 0.4-0.7 s) around `midi`.
inline std::vector<float> singPhrases(double sr, double seconds, const std::vector<Phrase>& phrases,
                                      std::vector<uint8_t>& voiced, unsigned seed = 7, double levelDb = -20.0,
                                      double formantShift = 1.0) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> nd(0, 1);
    std::uniform_real_distribution<double> ud(0, 1);
    const size_t n = (size_t) (seconds * sr);
    std::vector<float> out(n, 0.0f);
    voiced.assign(n, 0);
    Biquad f1, f2, f3, f4, cons;
    f1.set(Biquad::BandPass, 700 * formantShift, 5, 0, sr);
    f2.set(Biquad::BandPass, 1150 * formantShift, 7, 0, sr);
    f3.set(Biquad::BandPass, 2700 * formantShift, 9, 0, sr);
    f4.set(Biquad::BandPass, 3500 * formantShift, 9, 0, sr);
    cons.set(Biquad::HighPass, 3000, 0.7, 0, sr);
    const int scale[7] = { 0, 2, 4, 5, 7, 9, 11 };
    for (const Phrase& ph : phrases) {
        const size_t s0 = (size_t) (ph.start * sr), len = (size_t) (ph.length * sr);
        double phase = 0, t = 0, noteStart = 0, noteLen = 0.4 + 0.3 * ud(rng);
        double midi = ph.midi, prevMidi = ph.midi;
        for (size_t i = 0; i < len && s0 + i < n; ++i) {
            t = (double) i / sr;
            if (t - noteStart > noteLen) {
                noteStart = t;
                noteLen = 0.4 + 0.4 * ud(rng);
                prevMidi = midi;
                midi = ph.midi + scale[(int) (ud(rng) * 5)];
            }
            const double nt = t - noteStart;
            const double glide = std::min(1.0, nt / 0.05);
            const double vib = std::min(1.0, std::max(0.0, (nt - 0.2) / 0.2)) * 0.3 * std::sin(2 * M_PI * 5.5 * t);
            const double m = prevMidi + (midi - prevMidi) * glide + vib;
            const double f0 = 440.0 * std::pow(2.0, (m - 69) / 12.0);
            phase += f0 / sr;
            if (phase >= 1) phase -= 1;
            const int H = (int) std::min(80.0, 0.45 * sr / f0);
            double s = 0;
            for (int h = 1; h <= H; ++h) s += std::sin(2 * M_PI * h * phase) / h;
            const double env = std::min({ 1.0, t / 0.04, (ph.length - t) / 0.08 });
            float v = (float) (0.25 * s * env) + 0.004f * nd(rng) * (float) env;
            v = 1.3f * f1.process(v) + 0.9f * f2.process(v) + 0.5f * f3.process(v) + 0.3f * f4.process(v);
            // consonant at the phrase start ("s"/"t")
            if (t < 0.06) v += 0.25f * cons.process(nd(rng)) * (float) (1.0 - t / 0.06);
            out[s0 + i] += v;
            voiced[s0 + i] = 1;
        }
    }
    // normalise to the requested RMS over the voiced part
    double e = 0; size_t c = 0;
    for (size_t i = 0; i < n; ++i) if (voiced[i]) { e += (double) out[i] * out[i]; ++c; }
    const double g = dbToAmp(levelDb) / std::sqrt(e / std::max<size_t>(1, c) + 1e-30);
    for (float& v : out) v = (float) (v * g);
    return out;
}

inline std::vector<float> whiteNoise(size_t n, double levelDb, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> nd(0, 1);
    std::vector<float> x(n);
    const float g = (float) dbToAmp(levelDb);
    for (float& v : x) v = g * nd(rng);
    return x;
}

// pink-ish noise (Paul Kellet's filter), normalised to levelDb RMS
inline std::vector<float> pinkNoise(size_t n, double levelDb, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> nd(0, 1);
    std::vector<float> x(n);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, e = 0;
    for (size_t i = 0; i < n; ++i) {
        const double w = nd(rng);
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759;
        b2 = 0.96900 * b2 + w * 0.1538520; b3 = 0.86650 * b3 + w * 0.3104856;
        b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        const double p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
        b6 = w * 0.115926;
        x[i] = (float) p;
        e += p * p;
    }
    const double g = dbToAmp(levelDb) / std::sqrt(e / n);
    for (float& v : x) v = (float) (v * g);
    return x;
}

// Drum-and-bass style instrumental (stereo): kick, snare, hats, bass line, pad chords.
inline void beat(double sr, size_t n, std::vector<float>& L, std::vector<float>& R, unsigned seed = 3) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> nd(0, 1);
    L.assign(n, 0.0f);
    R.assign(n, 0.0f);
    const double bpm = 92, beatLen = 60.0 / bpm;
    Biquad hat, snareBp;
    hat.set(Biquad::HighPass, 7000, 0.7, 0, sr);
    snareBp.set(Biquad::BandPass, 1800, 0.8, 0, sr);
    const double bassNotes[4] = { 43, 43, 46, 41 };
    const double chord[4][3] = { { 55, 58, 62 }, { 55, 58, 62 }, { 58, 62, 65 }, { 53, 57, 60 } };
    double bassPh = 0, padPh[3] = { 0, 0, 0 };
    for (size_t i = 0; i < n; ++i) {
        const double t = (double) i / sr;
        const double b = t / beatLen;
        const int bar = (int) (b / 4) % 4;
        const double inBeat = (b - std::floor(b)) * beatLen;
        const double inHalf = (b * 2 - std::floor(b * 2)) * beatLen / 2;
        const int beatNo = (int) b % 4;
        // kick on 1 and 3
        double kick = 0;
        if (beatNo == 0 || beatNo == 2) kick = std::sin(2 * M_PI * (50 + 80 * std::exp(-inBeat * 30)) * inBeat) * std::exp(-inBeat * 9);
        // snare on 2 and 4
        double snare = 0;
        if (beatNo == 1 || beatNo == 3) snare = snareBp.process(nd(rng)) * 2.5 * std::exp(-inBeat * 14) + 0.3 * std::sin(2 * M_PI * 190 * inBeat) * std::exp(-inBeat * 20);
        // hats on eighths
        const double hats = hat.process(nd(rng)) * 0.5 * std::exp(-inHalf * 40);
        // bass
        const double bf = 440.0 * std::pow(2.0, (bassNotes[bar] - 69) / 12.0);
        bassPh += bf / sr; if (bassPh >= 1) bassPh -= 1;
        const double bass = 0.35 * (std::sin(2 * M_PI * bassPh) + 0.3 * std::sin(4 * M_PI * bassPh));
        // pad
        double pad = 0;
        for (int v = 0; v < 3; ++v) {
            const double pf = 440.0 * std::pow(2.0, (chord[bar][v] - 69) / 12.0);
            padPh[v] += pf / sr; if (padPh[v] >= 1) padPh[v] -= 1;
            pad += 0.06 * (2 * padPh[v] - 1);
        }
        L[i] = (float) (0.5 * kick + 0.35 * snare + 0.25 * hats + bass * 0.5 + pad * 0.8);
        R[i] = (float) (0.5 * kick + 0.35 * snare + 0.18 * hats + bass * 0.5 + pad * 0.6);
    }
}

inline bool readWav(const char* path, std::vector<std::vector<float>>& ch, int& sr) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    char id[4]; uint32_t sz;
    if (std::fread(id, 1, 4, f) != 4 || std::memcmp(id, "RIFF", 4)) { std::fclose(f); return false; }
    if (std::fread(&sz, 4, 1, f) != 1 || std::fread(id, 1, 4, f) != 4) { std::fclose(f); return false; }
    int fmt = 0, nch = 0, bits = 0;
    std::vector<uint8_t> data;
    while (std::fread(id, 1, 4, f) == 4 && std::fread(&sz, 4, 1, f) == 1) {
        if (!std::memcmp(id, "fmt ", 4)) {
            std::vector<uint8_t> b(std::max<uint32_t>(sz, 26));
            if (std::fread(b.data(), 1, sz, f) != sz) break;
            fmt = b[0] | (b[1] << 8); nch = b[2] | (b[3] << 8);
            sr = (int) (b[4] | (b[5] << 8) | (b[6] << 16) | ((uint32_t) b[7] << 24));
            bits = b[14] | (b[15] << 8);
            if (fmt == 0xFFFE && sz >= 26) fmt = b[24] | (b[25] << 8);
            if (sz & 1) std::fseek(f, 1, SEEK_CUR);
        } else if (!std::memcmp(id, "data", 4)) {
            data.resize(sz);
            data.resize(std::fread(data.data(), 1, sz, f));
        } else {
            std::fseek(f, (long) (sz + (sz & 1)), SEEK_CUR);
        }
    }
    std::fclose(f);
    if (nch < 1 || data.empty() || bits < 16) return false;
    const int bps = bits / 8;
    const size_t frames = data.size() / (size_t) (bps * nch);
    ch.assign((size_t) nch, std::vector<float>(frames));
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < nch; ++c) {
            const uint8_t* p = &data[(i * (size_t) nch + (size_t) c) * (size_t) bps];
            float v = 0;
            if (fmt == 3 && bits == 32) std::memcpy(&v, p, 4);
            else if (bits == 16) v = (float) (int16_t) (p[0] | (p[1] << 8)) / 32768.0f;
            else if (bits == 24) v = (float) ((int32_t) ((p[0] << 8) | (p[1] << 16) | ((uint32_t) p[2] << 24)) >> 8) / 8388608.0f;
            else if (bits == 32) v = (float) (int32_t) (p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24)) / 2147483648.0f;
            ch[(size_t) c][i] = v;
        }
    return true;
}

// 24-bit PCM, 1 or 2 channels
inline void writeWav(const std::string& path, const std::vector<std::vector<float>>& ch, int sr) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || ch.empty()) { if (f) std::fclose(f); return; }
    const uint16_t nc = (uint16_t) ch.size();
    const uint32_t n = (uint32_t) ch[0].size(), dataBytes = n * nc * 3;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataBytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(nc); w32((uint32_t) sr); w32((uint32_t) sr * nc * 3); w16((uint16_t) (nc * 3)); w16(24);
    std::fwrite("data", 1, 4, f); w32(dataBytes);
    for (uint32_t i = 0; i < n; ++i)
        for (uint16_t c = 0; c < nc; ++c) {
            const int32_t v = (int32_t) std::lround(std::clamp(ch[c][i], -1.0f, 1.0f) * 8388607.0f);
            const uint8_t b[3] = { (uint8_t) (v & 0xff), (uint8_t) ((v >> 8) & 0xff), (uint8_t) ((v >> 16) & 0xff) };
            std::fwrite(b, 1, 3, f);
        }
    std::fclose(f);
}

} // namespace tu
