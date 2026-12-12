#define _USE_MATH_DEFINES
// KoraVox — offline engine tests: pitch accuracy of harmonies, clicks/discontinuities,
// latency alignment, NaN safety, CPU time. Also renders demo WAV files.
#include "../src/dsp/Engine.h"
#include "../src/dsp/PitchDetector.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace koravox;

static int failures = 0;
static const bool onCI = std::getenv("GITHUB_ACTIONS") != nullptr;
#define CHECK(cond, ...) do { \
    if (!(cond)) { ++failures; std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); \
                   if (onCI) { std::printf("::error title=DSP test::" __VA_ARGS__); std::printf("\n"); } } \
    else { std::printf("  ok:   " __VA_ARGS__); std::printf("\n"); } } while (0)

// ------------------------------------------------------------------ synthetic singer
// Band-limited glottal pulse train through vowel formant resonators, with vibrato,
// jitter, breath noise and occasional "s" sibilants. Melody given as MIDI notes.
struct Singer {
    double sr;
    std::mt19937 rng{ 1234 };
    Singer(double s) : sr(s) {}
    std::vector<float> sing(const std::vector<std::pair<float, float>>& notes /* midi, seconds */,
                            bool sibilants, std::vector<float>* truthMidi = nullptr) {
        std::vector<float> out;
        double phase = 0;
        std::normal_distribution<float> nd(0, 1);
        Biquad f1, f2, f3, sib;
        // vowel "a": F1 750, F2 1200, F3 2600
        f1.set(Biquad::BandPass, 750, 6, 0, (float) sr);
        f2.set(Biquad::BandPass, 1200, 8, 0, (float) sr);
        f3.set(Biquad::BandPass, 2600, 10, 0, (float) sr);
        sib.set(Biquad::HighPass, 5500, 0.7f, 0, (float) sr);
        float prevMidi = notes.empty() ? 60 : notes[0].first;
        for (size_t k = 0; k < notes.size(); ++k) {
            float midi = notes[k].first;
            int len = (int) (notes[k].second * sr);
            bool rest = midi <= 0;
            for (int i = 0; i < len; ++i) {
                double t = (double) i / sr;
                float s = 0;
                if (!rest) {
                    // short portamento from previous note + delayed vibrato
                    float glide = (float) std::min(1.0, t / 0.06);
                    float base = prevMidi + (midi - prevMidi) * glide;
                    float vib = (float) (std::min(1.0, std::max(0.0, (t - 0.25) / 0.3)) * 0.35 * std::sin(2 * M_PI * 5.2 * t));
                    float mm = base + vib;
                    if (truthMidi) truthMidi->push_back(mm);
                    double f0 = 440.0 * std::pow(2.0, (mm - 69) / 12.0);
                    phase += f0 / sr;
                    if (phase >= 1) phase -= 1;
                    // sum of harmonics with -12 dB/oct tilt (band-limited)
                    int H = (int) std::min(60.0, 0.45 * sr / f0);
                    for (int h = 1; h <= H; ++h) s += (float) (std::sin(2 * M_PI * h * phase) / (h * 1.0));
                    s *= 0.25f;
                    float env = (float) std::min({ 1.0, t / 0.03, (notes[k].second - t) / 0.03 });
                    s *= env;
                    s += 0.003f * nd(rng); // breath
                    s = 1.2f * f1.process(s) + 0.8f * f2.process(s) + 0.4f * f3.process(s);
                } else {
                    if (truthMidi) truthMidi->push_back(0);
                    if (sibilants && t > 0.05 && t < notes[k].second - 0.05) s = 0.15f * sib.process(nd(rng));
                }
                out.push_back(s * 0.8f);
            }
            if (!rest) prevMidi = midi;
        }
        return out;
    }
};

static void writeWav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    uint32_t n = (uint32_t) L.size();
    uint32_t dataBytes = n * 2 * 2;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataBytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(2); w32((uint32_t) sr); w32((uint32_t) sr * 4); w16(4); w16(16);
    std::fwrite("data", 1, 4, f); w32(dataBytes);
    for (uint32_t i = 0; i < n; ++i) {
        int16_t a = (int16_t) std::lround(std::clamp(L[i], -1.0f, 1.0f) * 32767);
        int16_t b = (int16_t) std::lround(std::clamp(R[i], -1.0f, 1.0f) * 32767);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

struct RenderResult { std::vector<float> L, R; double seconds = 0; };

static RenderResult render(Engine& e, const EngineParams& p, const std::vector<float>& in, int block, double sr,
                           const std::vector<int>& midi = {}) {
    RenderResult r;
    r.L.resize(in.size()); r.R.resize(in.size());
    std::vector<float> inBuf(block);
    auto t0 = std::chrono::high_resolution_clock::now();
    for (size_t pos = 0; pos < in.size(); pos += block) {
        int n = (int) std::min<size_t>(block, in.size() - pos);
        std::memcpy(inBuf.data(), in.data() + pos, sizeof(float) * n);
        const float* ins[1] = { inBuf.data() };
        float* outs[2] = { r.L.data() + pos, r.R.data() + pos };
        e.process(ins, 1, outs, 2, n, p, midi.data(), (int) midi.size());
    }
    r.seconds = std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - t0).count();
    (void) sr;
    return r;
}

// Pitch track of a signal using the plugin's own detector (frame centre -> midi)
static std::vector<PitchFrame> track(const std::vector<float>& x, double sr) {
    PitchDetector d; d.prepare(sr);
    std::vector<PitchFrame> frames;
    int64_t last = -1;
    for (size_t i = 0; i < x.size(); i += 64) {
        int n = (int) std::min<size_t>(64, x.size() - i);
        d.push(x.data() + i, n);
        PitchFrame f = d.frameAt(d.time());
        if (f.centre != last) { frames.push_back(f); last = f.centre; }
    }
    return frames;
}

// largest sample-to-sample jump relative to local signal level — a click detector
static float clickScore(const std::vector<float>& x) {
    float worst = 0;
    const int W = 256;
    for (size_t i = W; i + 1 < x.size(); i += 1) {
        float d2 = std::fabs(x[i + 1] - 2 * x[i] + x[i - 1]); // second difference
        if (d2 < 1e-4f) continue;
        // compare with RMS second difference in the window
        if ((i % 32) != 0) continue;
        float acc = 0;
        for (size_t j = i - W; j < i; ++j) { float v = x[j + 1] - 2 * x[j] + x[j - 1]; acc += v * v; }
        float rms = std::sqrt(acc / W) + 1e-5f;
        worst = std::max(worst, d2 / rms);
    }
    return worst;
}

// power of the component at frequency f (Goertzel), over x[from, to)
static double tonePower(const std::vector<float>& x, size_t from, size_t to, double f, double sr) {
    const double w = 2.0 * M_PI * f / sr, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    const size_t n = to - from;
    for (size_t i = 0; i < n; ++i) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * M_PI * (double) i / (double) n);
        const double s0 = x[from + i] * win + c * s1 - s2;
        s2 = s1; s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}

int main(int argc, char** argv) {
    std::string outDir = argc > 1 ? argv[1] : ".";
    const double sr = 48000;
    Singer singer(sr);

    // ---------------------------------------------------------------- music helpers
    std::printf("[music]\n");
    {
        uint16_t cmaj = transposeMask(scaleMask(Scale::Major), 0);
        CHECK(stepInMask(60, 2, cmaj) == 64, "C + 2 scale steps = E");
        CHECK(stepInMask(64, 2, cmaj) == 67, "E + 2 scale steps = G");
        CHECK(stepInMask(62, 2, cmaj) == 65, "D + 2 scale steps = F (minor third)");
        CHECK(stepInMask(60, -3, cmaj) == 55, "C - 3 scale steps = G below");
        CHECK(stepInMask(60, 7, cmaj) == 72, "C + 7 scale steps = octave");
        uint16_t gmaj = transposeMask(scaleMask(Scale::Major), 7);
        CHECK(inMask(66, gmaj) && !inMask(65, gmaj), "G major contains F#, not F");
        uint16_t am = transposeMask(chordMask(ChordType::Minor), 9);
        CHECK(stepInMask(69, 1, am) == 72 && stepInMask(69, 2, am) == 76, "A minor chord tones above A: C, E");
        CHECK(stepInMask(71, 1, am) == 72 && stepInMask(71, -1, am) == 69, "B (not in Am) -> next chord tones C / A");
        CHECK(nearestInMask(61.4f, cmaj) == 62, "61.4 snaps to D in C major");
    }

    // ---------------------------------------------------------------- detector accuracy
    std::printf("[pitch detector]\n");
    {
        std::vector<float> truth;
        auto x = singer.sing({ { 48, 1.0f }, { 55, 1.0f }, { 64, 1.0f }, { 72, 1.0f }, { 79, 1.0f } }, false, &truth);
        auto fr = track(x, sr);
        int good = 0, total = 0;
        for (auto& f : fr) {
            if (f.centre < 0 || f.centre >= (int64_t) truth.size()) continue;
            float tm = truth[(size_t) f.centre];
            if (tm <= 0) continue;
            // ignore the 100 ms around note changes (portamento + onset)
            double ts = (double) f.centre / sr;
            double frac = ts - std::floor(ts);
            if (frac < 0.1 || frac > 0.97) continue;
            ++total;
            if (f.voiced && std::fabs(f.midi - tm) < 0.25f) ++good;
        }
        float pct = 100.0f * good / std::max(1, total);
        std::printf("  detector: %.1f%% of voiced frames within 25 cents (%d/%d)\n", pct, good, total);
        CHECK(pct > 95.0f, "pitch detector accuracy > 95%% (got %.1f%%)", pct);
    }

    Engine e;
    e.prepare(sr, 512);
    const int L = e.getLatencySamples();
    std::printf("[engine] latency = %d samples (%.1f ms)\n", L, 1000.0 * L / sr);

    // ---------------------------------------------------------------- dry path: bit-exact delay
    std::printf("[dry path]\n");
    {
        EngineParams p; p.compOn = false; p.hpfHz = 20; p.limiterOn = false; p.sibilanceGate = 0;
        auto x = singer.sing({ { 60, 1.0f } }, false);
        e.reset();
        auto r = render(e, p, x, 256, sr);
        double err = 0;
        for (size_t i = L; i < x.size(); ++i) err = std::max(err, (double) std::fabs(r.L[i] - x[i - L]));
        CHECK(err < 1e-4, "default settings = transparent delayed dry (max err %.2g)", err);
    }

    // ---------------------------------------------------------------- processed lead is sample-aligned with dry lead
    std::printf("[lead alignment]\n");
    {
        EngineParams p; p.compOn = false; p.hpfHz = 20; p.limiterOn = false; p.leadFormant = 0.001f; // forces the processed path
        auto x = singer.sing({ { 60, 1.5f } }, false);
        e.reset();
        auto r = render(e, p, x, 256, sr);
        int best = 0; double bc = -1e9;
        for (int d = L - 40; d <= L + 40; ++d) {
            double c = 0;
            for (size_t i = 30000; i < 60000; ++i) c += r.L[i] * x[i - d];
            if (c > bc) { bc = c; best = d; }
        }
        CHECK(best == L, "processed lead delay %d == reported latency %d", best, L);
    }

    // ---------------------------------------------------------------- harmony accuracy
    auto melody = std::vector<std::pair<float, float>>{ { 60, 0.8f }, { 62, 0.8f }, { 64, 0.8f }, { 65, 0.8f }, { 67, 0.8f },
                                                        { 0, 0.25f }, { 69, 0.8f }, { 71, 0.8f }, { 72, 1.2f } };
    std::vector<float> truth;
    auto voice = singer.sing(melody, true, &truth);

    auto checkVoice = [&](const char* name, EngineParams p, std::function<float(float)> expected, int voiceIdx,
                          const std::vector<int>& midi = {}) {
        // isolate a single harmony voice: lead muted, no fx
        p.leadMute = true; p.compOn = false; p.limiterOn = false; p.hpfHz = 20; p.humanize = 0; p.sibilanceGate = 0;
        p.harmonySnap = 1.0f;
        for (int i = 0; i < kNumVoices; ++i) p.voices[(size_t) i].on = (i == voiceIdx);
        p.voices[(size_t) voiceIdx].delayMs = 0; p.voices[(size_t) voiceIdx].levelDb = 0; p.voices[(size_t) voiceIdx].pan = 0;
        e.reset();
        auto r = render(e, p, voice, 256, sr, midi);
        std::vector<float> mono(r.L.size());
        for (size_t i = 0; i < mono.size(); ++i) mono[i] = r.L[i] + r.R[i];
        auto fr = track(mono, sr);
        int good = 0, total = 0;
        for (auto& f : fr) {
            int64_t src = f.centre - L;
            if (src < 0 || src >= (int64_t) truth.size()) continue;
            // skip transitions: only evaluate where the truth is stable +-60 ms
            bool stable = true;
            for (int64_t d = -(int64_t) (0.06 * sr); d <= (int64_t) (0.06 * sr); d += 480) {
                int64_t s = src + d;
                if (s < 0 || s >= (int64_t) truth.size() || truth[(size_t) s] <= 0 ||
                    std::fabs(std::round(truth[(size_t) s]) - std::round(truth[(size_t) src])) > 0.1f) { stable = false; break; }
            }
            if (!stable) continue;
            ++total;
            float exp = expected(std::round(truth[(size_t) src]));
            if (f.voiced && std::fabs(f.midi - exp) < 0.35f) ++good;
        }
        float pct = 100.0f * good / std::max(1, total);
        bool finite = true;
        for (float v : r.L) if (!std::isfinite(v)) { finite = false; break; }
        CHECK(finite, "%s: output finite", name);
        CHECK(pct > 90.0f, "%s: %.1f%% of stable frames on the right note (%d/%d)", name, pct, good, total);
        writeWav(outDir + "/test_" + name + ".wav", r.L, r.R, (int) sr);
        return r;
    };

    std::printf("[harmony]\n");
    uint16_t cmaj = transposeMask(scaleMask(Scale::Major), 0);
    {
        EngineParams p; p.mode = HarmonyMode::Scale; p.key = 0; p.scale = Scale::Major;
        p.voices[0].interval = 2;
        checkVoice("scale_third_up", p, [&](float n) { return (float) stepInMask((int) n, 2, cmaj); }, 0);
        p.voices[1].interval = -3;
        checkVoice("scale_sixth_down", p, [&](float n) { return (float) stepInMask((int) n, -3, cmaj); }, 1);
        p.voices[2].interval = 4;
        checkVoice("scale_fifth_up", p, [&](float n) { return (float) stepInMask((int) n, 4, cmaj); }, 2);
    }
    {
        EngineParams p; p.mode = HarmonyMode::Chord; p.chordRoot = 0; p.chord = ChordType::Major;
        uint16_t c = transposeMask(chordMask(ChordType::Major), 0);
        p.voices[0].interval = 1;
        checkVoice("chord_C_next_up", p, [&](float n) { return (float) stepInMask((int) n, 1, c); }, 0);
    }
    {
        EngineParams p; p.mode = HarmonyMode::Fixed; p.voices[3].interval = -12;
        checkVoice("fixed_octave_down", p, [&](float n) { return n - 12; }, 3);
    }
    {
        EngineParams p; p.mode = HarmonyMode::Midi;
        checkVoice("midi_E4", p, [&](float) { return 64.0f; }, 0, { 64 });
    }

    // ---------------------------------------------------------------- pitch correction
    std::printf("[pitch correction]\n");
    {
        // singer 35 cents flat on every note
        std::vector<std::pair<float, float>> flat;
        for (auto& n : melody) flat.push_back({ n.first > 0 ? n.first - 0.35f : 0, n.second });
        std::vector<float> truthFlat;
        auto x = singer.sing(flat, false, &truthFlat);
        EngineParams p; p.correction = 1.0f; p.retuneMs = 0; p.compOn = false; p.limiterOn = false; p.hpfHz = 20;
        e.reset();
        auto r = render(e, p, x, 256, sr);
        auto fr = track(r.L, sr);
        double errSum = 0, errSumIn = 0; int cnt = 0;
        for (auto& f : fr) {
            int64_t src = f.centre - L;
            if (src < 4800 || src >= (int64_t) truthFlat.size() || truthFlat[(size_t) src] <= 0 || !f.voiced) continue;
            float target = std::round(truthFlat[(size_t) src] + 0.35f);
            errSum += std::fabs(f.midi - target);
            errSumIn += std::fabs(truthFlat[(size_t) src] - target);
            ++cnt;
        }
        double before = 100 * errSumIn / std::max(1, cnt), after = 100 * errSum / std::max(1, cnt);
        std::printf("  mean error: input %.1f cents -> corrected %.1f cents\n", before, after);
        CHECK(after < 15.0, "autotune pulls a flat singer in tune (%.1f -> %.1f cents)", before, after);
        writeWav(outDir + "/test_autotune_in.wav", x, x, (int) sr);
        writeWav(outDir + "/test_autotune_out.wav", r.L, r.R, (int) sr);
    }

    // ---------------------------------------------------------------- natural (non-zero retune) correction
    {
        std::vector<std::pair<float, float>> off;
        int k = 0;
        for (auto& n : melody) off.push_back({ n.first > 0 ? n.first + ((k++ % 2) ? 0.3f : -0.3f) : 0, n.second });
        std::vector<float> truthOff;
        auto x = singer.sing(off, false, &truthOff);
        EngineParams p; p.correction = 1.0f; p.retuneMs = 40; p.compOn = false; p.limiterOn = false; p.hpfHz = 20;
        e.reset();
        auto r = render(e, p, x, 256, sr);
        auto fr = track(r.L, sr);
        double errSum = 0, errSumIn = 0; int cnt = 0;
        for (auto& f : fr) {
            int64_t src = f.centre - L;
            if (src < 4800 || src >= (int64_t) truthOff.size() || truthOff[(size_t) src] <= 0 || !f.voiced) continue;
            // held part of each note only (from 200 ms after the note change)
            bool held = true;
            for (int64_t d = -(int64_t) (0.2 * sr); d <= 0; d += 480) {
                int64_t s2 = src + d;
                if (s2 < 0 || truthOff[(size_t) s2] <= 0 || std::fabs(truthOff[(size_t) s2] - truthOff[(size_t) src]) > 0.45f) { held = false; break; }
            }
            if (!held) continue;
            float target = std::round(truthOff[(size_t) src]);
            errSum += std::fabs(f.midi - target);
            errSumIn += std::fabs(truthOff[(size_t) src] - target);
            ++cnt;
        }
        double before = 100 * errSumIn / std::max(1, cnt), after = 100 * errSum / std::max(1, cnt);
        std::printf("  retune 40 ms, held notes: input %.1f cents -> corrected %.1f cents\n", before, after);
        CHECK(after < 12.0, "natural retune speed still brings held notes in tune (%.1f -> %.1f cents)", before, after);
    }

    // ---------------------------------------------------------------- voice changer purity: no dry leak, no sub-f0 energy
    std::printf("[lead shift purity]\n");
    {
        // steady harmonic tone (no vibrato, no noise) shifted by whole semitones
        const double f0 = 246.94;
        std::vector<float> x((size_t) (3.0 * sr));
        for (size_t i = 0; i < x.size(); ++i) {
            double v = 0;
            for (int h = 1; h <= 30; ++h) v += std::sin(2.0 * M_PI * h * f0 * (double) i / sr) / h;
            x[i] = (float) (0.15 * v);
        }
        double worstLeak = -200, worstSub = -200;
        for (int shift : { 1, -3, 5 }) {
            EngineParams p; p.leadPitch = (float) shift; p.compOn = false; p.limiterOn = false; p.hpfHz = 20;
            e.reset();
            auto r = render(e, p, x, 256, sr);
            const size_t a = (size_t) (1.0 * sr), b = (size_t) (2.5 * sr);
            const double fNew = f0 * std::pow(2.0, shift / 12.0);
            const double pNew = tonePower(r.L, a, b, fNew, sr);
            const double leak = 10 * std::log10(tonePower(r.L, a, b, f0, sr) / pNew + 1e-30);
            double sub = 0;
            for (double f = 40; f < fNew * 0.9; f += 2.0) sub += tonePower(r.L, a, b, f, sr);
            const double subDb = 10 * std::log10(sub / pNew + 1e-30);
            std::printf("  shift %+d: original pitch left %.1f dB, energy below new f0 %.1f dB\n", shift, leak, subDb);
            worstLeak = std::max(worstLeak, leak); worstSub = std::max(worstSub, subDb);
        }
        CHECK(worstLeak < -45.0, "no unshifted voice leaks into the shifted lead (%.1f dB)", worstLeak);
        CHECK(worstSub < -35.0, "no rumble / sub-harmonics below the new pitch (%.1f dB)", worstSub);
    }

    // ---------------------------------------------------------------- key detection
    std::printf("[key detection]\n");
    {
        uint16_t g = transposeMask(scaleMask(Scale::Major), 7);
        (void) g;
        // a tune in G major that keeps coming back to G and D
        std::vector<std::pair<float, float>> tune = { { 67, 0.6f }, { 71, 0.4f }, { 74, 0.6f }, { 72, 0.3f }, { 71, 0.3f },
                                                      { 69, 0.5f }, { 67, 0.8f }, { 0, 0.2f }, { 66, 0.4f }, { 67, 0.4f },
                                                      { 69, 0.4f }, { 71, 0.6f }, { 74, 0.8f }, { 76, 0.3f }, { 74, 0.3f },
                                                      { 72, 0.3f }, { 71, 0.4f }, { 69, 0.4f }, { 62, 0.5f }, { 67, 1.2f } };
        auto x = singer.sing(tune, false);
        e.reset();
        EngineParams p;
        e.startKeyDetection();
        render(e, p, x, 512, sr);
        auto k = e.getKeyEstimate();
        e.stopKeyDetection();
        std::printf("  estimate: key %d %s, confidence %.2f, %.1f s of singing counted\n", k.key, k.minor ? "minor" : "major", k.confidence, k.seconds);
        const bool ok = (k.key == 7 && !k.minor) || (k.key == 4 && k.minor); // G major or its relative E minor (same notes)
        CHECK(ok, "detects G major from a sung tune");
        float h[12] = {};
        CHECK(Engine::estimateKey(h).key < 0, "no key reported before enough singing is heard");
    }

    // ---------------------------------------------------------------- full preset: clicks, CPU, NaN
    std::printf("[full chain]\n");
    {
        EngineParams p;
        p.mode = HarmonyMode::Scale;
        p.voices[0] = { true, 2, -4, -0.6f, 0, 0, 0 };
        p.voices[1] = { true, 4, -6, 0.6f, 0, 0, 0 };
        p.voices[2] = { true, -3, -7, -0.3f, 0, 0, 0 };
        p.voices[3] = { true, 7, -10, 0.3f, 0, 0, 0 };
        p.voices[4] = { true, -7, -9, 0.0f, 0, 0, 0 };
        p.voices[5] = { true, 9, -12, 0.8f, 0, 0, 0 };
        p.doubleLevelDb = -8; p.correction = 0.5f;
        p.deEss = 0.5f; p.presenceDb = 2; p.airDb = 2; p.reverbMix = 0.2f; p.echoMix = 0.1f;
        e.reset();
        auto r = render(e, p, voice, 512, sr);
        bool finite = true; float peak = 0;
        for (size_t i = 0; i < r.L.size(); ++i) { if (!std::isfinite(r.L[i]) || !std::isfinite(r.R[i])) finite = false; peak = std::max(peak, std::fabs(r.L[i])); }
        double audioSec = voice.size() / sr;
        double cpu = 100.0 * r.seconds / audioSec;
        std::printf("  6 voices + lead + doubler + chain: %.1f%% of one core (%.2fs for %.2fs audio)\n", cpu, r.seconds, audioSec);
        CHECK(finite, "no NaN/Inf");
        CHECK(peak <= 0.95f, "limiter keeps peak <= -0.5 dBFS (peak %.3f)", peak);
        CHECK(cpu < 35.0, "CPU budget (%.1f%% of one core)", cpu);
        CHECK(e.lateGrains() == 0, "analysis is never late (late grains: %d)", e.lateGrains());

        // per-callback cost at a small host buffer: the slowest callbacks are what make a host crackle
        const int blk = 128;
        std::vector<double> times;
        std::vector<float> inBuf(blk), oL(blk), oR(blk);
        e.reset();
        for (size_t pos = 0; pos + blk <= voice.size(); pos += blk) {
            std::memcpy(inBuf.data(), voice.data() + pos, sizeof(float) * blk);
            const float* ins[1] = { inBuf.data() };
            float* outs[2] = { oL.data(), oR.data() };
            auto t0 = std::chrono::high_resolution_clock::now();
            e.process(ins, 1, outs, 2, blk, p, nullptr, 0);
            times.push_back(std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - t0).count());
        }
        std::sort(times.begin(), times.end());
        const double budget = blk / sr;
        const double p999 = 100.0 * times[(size_t) (0.999 * (double) (times.size() - 1))] / budget;
        const double worst = 100.0 * times.back() / budget;
        std::printf("  %d-sample callbacks: 99.9th percentile %.1f%%, worst %.1f%% of the real-time budget\n", blk, p999, worst);
        // shared CI machines are noisy: there only a real-time failure counts
        CHECK(p999 < (onCI ? 100.0 : 40.0), "steady callback cost, no CPU spikes (99.9th pct %.1f%% of budget)", p999);
        writeWav(outDir + "/demo_choir_in.wav", voice, voice, (int) sr);
        writeWav(outDir + "/demo_choir_out.wav", r.L, r.R, (int) sr);
    }

    // ---------------------------------------------------------------- clicks on a single harmony voice (pure sine-ish input)
    std::printf("[clicks]\n");
    {
        EngineParams p; p.mode = HarmonyMode::Scale; p.leadMute = true; p.compOn = false; p.limiterOn = false; p.hpfHz = 20;
        p.voices[0].on = true; p.voices[0].interval = 2; p.voices[0].levelDb = 0;
        p.humanize = 0; p.sibilanceGate = 0;
        auto x = singer.sing({ { 57, 1.5f }, { 59, 1.5f }, { 60, 1.5f } }, false);
        e.reset();
        auto r = render(e, p, x, 333, sr);
        float sIn = clickScore(x);
        float sOut = clickScore(std::vector<float>(r.L.begin() + L, r.L.end()));
        std::printf("  click score: input %.1f, harmony %.1f\n", sIn, sOut);
        CHECK(sOut < std::max(12.0f, sIn * 2.0f), "no clicks / discontinuities in shifted voice (score %.1f, input %.1f)", sOut, sIn);
    }

    // ---------------------------------------------------------------- numerical safety: big fixed shifts starting in silence
    std::printf("[numerical safety]\n");
    {
        bool allFinite = true;
        for (int shift : { -24, -19, -12, -7, -1, 1, 5, 12, 24 }) {
            EngineParams p; p.mode = HarmonyMode::Fixed;
            for (int v = 0; v < kNumVoices; ++v) { p.voices[(size_t) v].on = true; p.voices[(size_t) v].interval = shift; p.voices[(size_t) v].formant = (float) (v - 3); }
            p.correction = 1; p.leadPitch = (float) shift / 2; p.leadFormant = -3;
            std::vector<float> x(48000, 0.0f);                    // 1 s of digital silence first
            auto sung = singer.sing({ { 57, 1.0f } }, false);
            x.insert(x.end(), sung.begin(), sung.end());
            x.insert(x.end(), 24000, 0.0f);                       // and silence again
            e.reset();
            auto r = render(e, p, x, 256, sr);
            for (size_t i = 0; i < r.L.size(); ++i)
                if (!std::isfinite(r.L[i]) || !std::isfinite(r.R[i])) { allFinite = false; break; }
        }
        CHECK(allFinite, "no NaN/Inf for any shift, starting from digital silence");
    }

    // ---------------------------------------------------------------- block-size independence
    std::printf("[block size]\n");
    {
        EngineParams p; p.voices[0].on = true; p.voices[0].interval = 2; p.humanize = 0;
        e.reset(); auto a = render(e, p, voice, 64, sr);
        e.reset(); auto b = render(e, p, voice, 1024, sr);
        double diff = 0, ref = 0;
        for (size_t i = 0; i < a.L.size(); ++i) { diff += std::pow(a.L[i] - b.L[i], 2); ref += a.L[i] * a.L[i]; }
        double db = 10 * std::log10(diff / std::max(ref, 1e-12) + 1e-20);
        std::printf("  difference 64 vs 1024 sample blocks: %.1f dB\n", db);
        CHECK(db < -40.0, "result does not depend on host buffer size (%.1f dB)", db);
    }

    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL TESTS PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
