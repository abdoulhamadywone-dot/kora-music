// KoraVox — harmony voice quality meter (developer tool, not shipped).
//
// A synthetic singer (glottal pulses with jitter and shimmer, vowels that change, vibrato,
// legato and breaths) is sung once at its own pitch and once, for comparison, by the same
// "singer" N semitones higher or lower: that second take is the perfect harmony, with the same
// formants and the same breath. The KoraVox harmony voice is compared with it frame by frame:
//   - spectral distance (dB) between the two, over 80 Hz - 8 kHz: artefacts show up as frames
//     where the distance jumps (buzz, warble, gaps, metallic grains);
//   - roughness: energy found between the harmonics of the expected pitch, relative to the
//     energy on the harmonics, minus the same measure on the perfect harmony.
//
//   koravox_harmonyq [out-folder]        (writes the renders as WAV files when a folder is given)
#include "../src/dsp/Engine.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace koravox;

static const double kPiD = 3.14159265358979323846;

struct Note { float midi, seconds; int vowel; };

// vowels: a, e, i, o, u   (F1, F2, F3)
static const float kVowels[5][3] = { { 750, 1200, 2600 }, { 450, 1900, 2600 }, { 300, 2300, 3000 }, { 480, 900, 2500 }, { 330, 800, 2300 } };

struct Formant {
    // two-pole resonator, coefficients updated slowly so vowels glide
    double a1 = 0, a2 = 0, g = 0, y1 = 0, y2 = 0;
    void set(double f, double bw, double sr) {
        const double r = std::exp(-kPiD * bw / sr);
        a1 = 2 * r * std::cos(2 * kPiD * f / sr); a2 = -r * r; g = 1 - r;
    }
    double process(double x) { const double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

// sings the melody `shift` semitones away; same random numbers for every take
static std::vector<float> sing(const std::vector<Note>& notes, float shift, double sr, std::vector<float>* f0Track) {
    std::mt19937 rng(77);
    std::normal_distribution<double> nd(0, 1);
    std::vector<float> out;
    Formant fm[3];
    double cur[3] = { kVowels[0][0], kVowels[0][1], kVowels[0][2] };
    double phase = 0, jitter = 0, shimmer = 1;
    float prevMidi = notes[0].midi;
    std::mt19937 rngP(5);                                       // per-period random numbers
    std::normal_distribution<double> ndP(0, 1);
    for (const auto& n : notes) {
        const int len = (int) (n.seconds * sr);
        const bool rest = n.midi <= 0;
        for (int i = 0; i < len; ++i) {
            const double t = (double) i / sr;
            double s = 0;
            // vowel formants glide to the note's vowel
            for (int k = 0; k < 3; ++k) {
                cur[k] += (kVowels[n.vowel][k] - cur[k]) * (1.0 - std::exp(-1.0 / (0.04 * sr)));
                fm[k].set(cur[k], 60.0 + 30.0 * k, sr);
            }
            const double breath = 0.004 * nd(rng);
            if (!rest) {
                const double glide = std::min(1.0, t / 0.08);
                const double base = prevMidi + (n.midi - prevMidi) * (glide * glide * (3 - 2 * glide));
                const double vib = std::clamp((t - 0.3) / 0.4, 0.0, 1.0) * 0.4 * std::sin(2 * kPiD * 5.4 * t);
                const double mm = base + vib + shift;
                if (f0Track) f0Track->push_back((float) mm);
                const double f0 = 440.0 * std::pow(2.0, (mm - 69) / 12.0) * (1.0 + jitter);
                phase += f0 / sr;
                if (phase >= 1) {                                  // a new glottal period
                    phase -= 1;
                    jitter = 0.006 * ndP(rngP);
                    shimmer = 1.0 + 0.06 * ndP(rngP);
                }
                // band-limited glottal source, -12 dB / octave
                const int H = (int) std::min(80.0, 0.45 * sr / f0);
                double g = 0;
                for (int h = 1; h <= H; ++h) g += std::sin(2 * kPiD * h * phase) / (h * std::sqrt((double) h));
                const double env = std::min({ 1.0, t / 0.04, (n.seconds - t) / 0.05 });
                s = 0.18 * g * env * shimmer + breath * (0.6 + env);
            } else {
                if (f0Track) f0Track->push_back(0.0f);
                s = breath * 0.8;
            }
            const double y = 1.4 * fm[0].process(s) + 1.0 * fm[1].process(s) + 0.5 * fm[2].process(s);
            out.push_back((float) (y * 2.2));
        }
        if (!rest) prevMidi = n.midi;
    }
    return out;
}

// ------------------------------------------------------------------ FFT (radix 2)
static void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2 * kPiD / (double) len;
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1);
            for (size_t j = 0; j < len / 2; ++j) {
                auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl;
            }
        }
    }
}

static std::vector<double> spectrum(const std::vector<float>& x, size_t centre, size_t N) {
    std::vector<std::complex<double>> a(N);
    for (size_t i = 0; i < N; ++i) {
        const size_t k = centre - N / 2 + i;
        const double w = 0.5 - 0.5 * std::cos(2 * kPiD * (double) i / (double) N);
        a[i] = k < x.size() ? x[k] * w : 0.0;
    }
    fft(a);
    std::vector<double> p(N / 2);
    for (size_t i = 0; i < N / 2; ++i) p[i] = std::norm(a[i]);
    return p;
}

struct Score { double medianDist = 0, p95Dist = 0, roughness = 0; int glitches = 0; };

static Score compare(const std::vector<float>& got, const std::vector<float>& ideal, const std::vector<float>& f0, double sr) {
    const size_t N = 2048, hop = 1024;
    std::vector<double> dists;
    double roughSum = 0; int roughN = 0; int glitches = 0;
    for (size_t c = N; c + N < std::min(got.size(), ideal.size()); c += hop) {
        // only steady sung frames: f0 known and stable within the frame
        bool ok = true; float lo = 1e9f, hi = -1e9f;
        for (size_t k = c - N / 2; k < c + N / 2; k += 64) {
            if (f0[k] <= 0) { ok = false; break; }
            lo = std::min(lo, f0[k]); hi = std::max(hi, f0[k]);
        }
        if (!ok || hi - lo > 1.2f) continue;
        auto A = spectrum(got, c, N), B = spectrum(ideal, c, N);
        // smoothed log spectra (1/6 octave-ish) so harmonics' exact phase does not matter
        double num = 0, den = 0;
        const double binHz = sr / (double) N;
        for (double f = 80; f < 8000; f *= 1.06) {
            const size_t b0 = (size_t) (f / binHz), b1 = std::max(b0 + 1, (size_t) (f * 1.06 / binHz));
            double ea = 0, eb = 0;
            for (size_t b = b0; b < b1 && b < A.size(); ++b) { ea += A[b]; eb += B[b]; }
            const double w = std::sqrt(eb) + 1e-12;
            num += w * std::fabs(10 * std::log10((ea + 1e-12) / (eb + 1e-12)));
            den += w;
        }
        const double d = num / den;
        dists.push_back(d);
        if (d > 6.0) { ++glitches; if (std::getenv("HQ_VERBOSE")) std::printf("      glitch at %.2f s: %.1f dB\n", (double) c / sr, d); }
        // roughness: energy between harmonics of the expected pitch (100 Hz - 5 kHz)
        const double fz = 440.0 * std::pow(2.0, (f0[c] - 69) / 12.0);
        auto rough = [&](const std::vector<double>& P) {
            double on = 0, off = 0;
            for (size_t b = (size_t) (100 / binHz); b < (size_t) (5000 / binHz); ++b) {
                const double f = (double) b * binHz, h = f / fz, dist = std::fabs(h - std::round(h));
                if (dist < 0.2) on += P[b]; else if (dist > 0.3) off += P[b];
            }
            return 10 * std::log10((off + 1e-15) / (on + 1e-15));
        };
        if (hi - lo < 0.3f) { roughSum += rough(A) - rough(B); ++roughN; }
    }
    Score s;
    if (dists.empty()) return s;
    std::sort(dists.begin(), dists.end());
    s.medianDist = dists[dists.size() / 2];
    s.p95Dist = dists[(size_t) (0.95 * (double) (dists.size() - 1))];
    s.roughness = roughN ? roughSum / roughN : 0;
    s.glitches = glitches;
    return s;
}

static void writeWav(const std::string& path, const std::vector<float>& x, int sr) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t) x.size(), bytes = n * 2;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(1); w32((uint32_t) sr); w32((uint32_t) sr * 2); w16(2); w16(16);
    std::fwrite("data", 1, 4, f); w32(bytes);
    for (float v : x) { int16_t s = (int16_t) std::lround(std::clamp(v, -1.0f, 1.0f) * 32767); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

int main(int argc, char** argv) {
    const std::string outDir = argc > 1 ? argv[1] : "";
    const double sr = 48000;
    // a phrase: legato notes on several vowels, a breath, then a second phrase, male-ish range
    const std::vector<Note> melody = {
        { 55, 0.6f, 0 }, { 57, 0.5f, 1 }, { 59, 0.7f, 0 }, { 60, 1.0f, 3 }, { 0, 0.35f, 0 },
        { 62, 0.5f, 2 }, { 60, 0.5f, 0 }, { 59, 0.6f, 4 }, { 57, 1.2f, 0 }, { 0, 0.4f, 0 },
        { 64, 0.45f, 1 }, { 62, 0.45f, 0 }, { 60, 0.9f, 3 } };
    std::vector<float> f0;
    const auto voice = sing(melody, 0, sr, &f0);
    if (!outDir.empty()) writeWav(outDir + "/hq_input.wav", voice, (int) sr);

    Engine e;
    e.prepare(sr, 256);
    const int L = e.getLatencySamples();
    std::printf("shift  median-dist  p95-dist  glitch-frames  roughness(+dB vs perfect)\n");
    double worstP95 = 0, sumMed = 0; int count = 0;
    for (int shift : { 0, 3, 4, 7, -5, -8, 12, -12 }) {
        EngineParams p;
        p.mode = HarmonyMode::Fixed;
        p.leadMute = true; p.compOn = false; p.limiterOn = false; p.hpfHz = 20; p.humanize = 0; p.sibilanceGate = 0;
        p.eqOn = false; p.spaceOn = false; p.smoothOn = false;
        for (int i = 0; i < kNumVoices; ++i) p.voices[(size_t) i].on = i == 0;
        p.voices[0].interval = shift; p.voices[0].levelDb = 0; p.voices[0].pan = 0; p.voices[0].delayMs = 0;
        p.voices[0].detuneCents = 0; p.voices[0].formant = 0;
        p.glideMs = 1;
        e.reset();
        std::vector<float> L0(voice.size()), R0(voice.size());
        for (size_t pos = 0; pos < voice.size(); pos += 256) {
            const int n = (int) std::min<size_t>(256, voice.size() - pos);
            const float* ins[1] = { voice.data() + pos };
            float* outs[2] = { L0.data() + pos, R0.data() + pos };
            e.process(ins, 1, outs, 2, n, p, nullptr, 0);
        }
        std::vector<float> got(voice.size(), 0.0f);
        // pan law: centre = -3 dB per side; L + R gives the voice at about +3 dB, scale back
        for (size_t i = 0; i + (size_t) L < voice.size(); ++i) got[i] = (L0[i + (size_t) L] + R0[i + (size_t) L]) * 0.7071f;
        const auto ideal = sing(melody, (float) shift, sr, nullptr);
        // level match (the meter is about the sound, not the gain)
        double eg = 0, ei = 0;
        for (size_t i = 0; i < got.size(); ++i) { eg += (double) got[i] * got[i]; ei += (double) ideal[i] * ideal[i]; }
        const float k = (float) std::sqrt(ei / (eg + 1e-20));
        for (auto& v : got) v *= k;
        const Score s = compare(got, ideal, f0, sr);
        std::printf("%+4d   %8.2f dB  %6.2f dB  %6d        %+6.2f\n", shift, s.medianDist, s.p95Dist, s.glitches, s.roughness);
        worstP95 = std::max(worstP95, s.p95Dist); sumMed += s.medianDist; ++count;
        if (!outDir.empty()) {
            writeWav(outDir + "/hq_voice_" + std::to_string(shift) + ".wav", got, (int) sr);
            writeWav(outDir + "/hq_ideal_" + std::to_string(shift) + ".wav", ideal, (int) sr);
        }
    }
    std::printf("average median %.2f dB, worst p95 %.2f dB\n", sumMed / count, worstP95);
    return 0;
}
