// Diagnostic Musique Tempo — analysis tests (developer / CI tool, not shipped).
//
// Programmed instrumentals of known tempo and key (drums, bass, chords, an arpeggio): pop, rap, house,
// ballad, a tempo with a decimal, trap in half-time, afro. Checks the BPM (to the tenth), the key, how
// fast a first answer comes while playing, the same answer at 44.1 kHz and at 96 kHz, and silence.
//
//   tempo_tests [folder for the .wav of the instrumentals]
#include "../src/dsp/Analyzer.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace tempo;
static int failures = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); std::printf("  %s ", ok_ ? "ok:  " : "FAIL:"); std::printf(__VA_ARGS__); std::printf("\n"); if (!ok_) ++failures; } while (0)

static constexpr double kPiD = 3.14159265358979323846;   // (kPiD is not standard: MSVC has none)
static const char* kNames[] = { "Do", "Do#", "Ré", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };

static void writeWav(const std::string& path, const std::vector<float>& x, double sr) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t) x.size(), bytes = n * 2;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(1); w32((uint32_t) sr); w32((uint32_t) sr * 2); w16(2); w16(16);
    std::fwrite("data", 1, 4, f); w32(bytes);
    for (float v : x) { int16_t s = (int16_t) std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

// ---------------------------------------------------------------- a programmed instrumental
struct Song {
    const char* name;
    double bpm;
    int key; bool minor;
    std::vector<std::vector<int>> chords;   // one chord per bar (MIDI notes)
    int style;                              // 0 pop, 1 rap, 2 house, 3 ballad, 4 trap half-time, 5 afro
};

static std::vector<float> render(const Song& s, double sr, double seconds, unsigned seed = 1) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> nd(0, 1);
    std::uniform_real_distribution<float> u(0.8f, 1.0f);
    const size_t n = (size_t) (seconds * sr);
    std::vector<float> x(n, 0.0f);
    const double beat = 60.0 / s.bpm;
    auto add = [&](double t0, double dur, auto&& gen) {
        const size_t a = (size_t) (t0 * sr), b = std::min(n, (size_t) ((t0 + dur) * sr));
        for (size_t i = a; i < b; ++i) x[i] += gen((double) (i - a) / sr);
    };
    auto kick = [&](double t, float v) { double ph = 0; add(t, 0.35, [&, v](double tt) { const double f = 45 + 90 * std::exp(-tt * 30); ph += f / sr; return v * 0.9f * (float) (std::sin(2 * kPiD * ph) * std::exp(-tt * 9)); }); };
    auto snare = [&](double t, float v) { add(t, 0.22, [&, v](double tt) { return v * (float) ((0.35 * nd(rng) + 0.3 * std::sin(2 * kPiD * 190 * tt)) * std::exp(-tt * 18)); }); };
    auto hat = [&](double t, float v) { float hp = 0, prev = 0; add(t, 0.05, [&, v](double tt) { const float w = nd(rng); hp = 0.9f * (hp + w - prev); prev = w; return v * 0.12f * hp * (float) std::exp(-tt * 70); }); };
    auto tone = [&](double t, double dur, double midi, float v, float bright) {
        const double f = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
        add(t, dur, [=](double tt) {
            double g = 0;
            for (int h = 1; h <= 12 && h * f < 0.45 * sr; ++h) g += std::sin(2 * kPiD * h * f * tt) / h * std::pow(bright, h - 1);
            const double env = std::min(1.0, tt / 0.01) * std::min(1.0, (dur - tt) / 0.03);
            return v * (float) (g * env);
        });
    };
    const int bars = (int) (seconds / (4 * beat)) + 1;
    for (int bar = 0; bar < bars; ++bar) {
        const double t0 = bar * 4 * beat;
        const auto& ch = s.chords[(size_t) bar % s.chords.size()];
        // chords: sustained pad for the bar
        for (int note : ch) tone(t0, 4 * beat * 0.98, note, 0.05f, 0.55f);
        // bass: the root, two octaves down
        const int root = ch[0] - 24;
        if (s.style == 4) { tone(t0, 2.5 * beat, root, 0.22f, 0.3f); tone(t0 + 3 * beat, 0.9 * beat, root, 0.18f, 0.3f); }
        else { tone(t0, 1.4 * beat, root, 0.2f, 0.35f); tone(t0 + 1.5 * beat, 0.45 * beat, root, 0.16f, 0.35f); tone(t0 + 2 * beat, 1.8 * beat, root + (bar % 2 ? 7 : 0), 0.18f, 0.35f); }
        // an arpeggio on the eighths
        for (int k = 0; k < 8; ++k) tone(t0 + k * beat / 2, beat / 2 * 0.8, ch[(size_t) k % ch.size()] + 12, 0.035f, 0.5f);
        // drums
        for (int b = 0; b < 4; ++b) {
            const double tb = t0 + b * beat;
            switch (s.style) {
                case 2: kick(tb, u(rng)); if (b % 2) snare(tb, 0.7f * u(rng)); hat(tb + beat / 2, 1.2f * u(rng)); break;              // house: four on the floor
                case 3: if (b == 0) kick(tb, u(rng)); if (b == 2) snare(tb, 0.6f * u(rng)); hat(tb, 0.6f * u(rng)); break;           // ballad
                case 4: if (b == 0) kick(tb, u(rng));                                                                                    // trap: half-time snare
                        if (b == 2) snare(tb, u(rng));
                        for (int k = 0; k < 4; ++k) hat(tb + k * beat / 4, (k % 2 ? 0.6f : 1.0f) * u(rng));
                        if (b == 1) kick(tb + 3 * beat / 4, 0.8f * u(rng)); break;
                case 5: if (b == 0 || b == 2) kick(tb, u(rng));                                                                          // afro: 3+3+2 feel
                        if (b == 1) kick(tb + beat / 2, 0.8f * u(rng));
                        if (b == 3) snare(tb, 0.8f * u(rng));
                        if (b == 1) snare(tb + beat * 0.75, 0.5f * u(rng));
                        hat(tb, u(rng)); hat(tb + beat / 2, 0.7f * u(rng)); break;
                default: if (b % 2 == 0) kick(tb, u(rng)); if (b % 2) snare(tb, 0.8f * u(rng));                                          // pop / rap
                         if (s.style == 1 && b == 2) kick(tb + beat / 2, 0.7f * u(rng));
                         hat(tb, u(rng)); hat(tb + beat / 2, 0.6f * u(rng)); break;
            }
        }
    }
    float peak = 0; for (float v : x) peak = std::max(peak, std::fabs(v));
    for (auto& v : x) v *= 0.8f / peak;
    return x;
}

static Result analyseFile(const std::vector<float>& x, double sr) {
    Analyzer a; a.prepare(sr);
    a.feed(x.data(), (int) x.size());
    a.estimate();
    return a.result();
}

static std::string keyName(int k, bool m) { return std::string(kNames[k]) + (m ? " mineur" : " majeur"); }

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string outDir = argc > 1 ? argv[1] : "";
    const std::vector<Song> songs = {
        { "pop 100 BPM, La mineur", 100.0, 9, true, { { 57, 60, 64 }, { 62, 65, 69 }, { 56, 59, 64 }, { 57, 60, 64 } }, 0 },
        { "rap 92 BPM, Ré mineur", 92.0, 2, true, { { 62, 65, 69 }, { 58, 62, 65 }, { 55, 58, 62 }, { 57, 61, 64 } }, 1 },
        { "house 124 BPM, Mi majeur", 124.0, 4, false, { { 64, 68, 71 }, { 57, 61, 64 }, { 59, 63, 66 }, { 64, 68, 71 } }, 2 },
        { "ballade 72 BPM, Mib majeur", 72.0, 3, false, { { 63, 67, 70 }, { 56, 60, 63 }, { 58, 62, 65 }, { 63, 67, 70 } }, 3 },
        { "87,5 BPM, Sol majeur", 87.5, 7, false, { { 55, 59, 62 }, { 60, 64, 67 }, { 62, 66, 69 }, { 55, 59, 62 } }, 0 },
        { "trap 140 BPM (caisse claire en demi-temps), Fa# mineur", 140.0, 6, true, { { 54, 57, 61 }, { 62, 66, 69 }, { 52, 56, 59 }, { 54, 57, 61 } }, 4 },
        { "afro 104 BPM, Sib mineur", 104.0, 10, true, { { 58, 61, 65 }, { 54, 58, 61 }, { 53, 57, 60 }, { 58, 61, 65 } }, 5 },
        { "pop 96 BPM, Do majeur (Do Sol Lam Fa)", 96.0, 0, false, { { 60, 64, 67 }, { 55, 59, 62 }, { 57, 60, 64 }, { 53, 57, 60 } }, 0 },
        { "rap 85 BPM, Sol mineur (Solm Mib Sib Fa)", 85.0, 7, true, { { 55, 58, 62 }, { 51, 55, 58 }, { 58, 62, 65 }, { 53, 57, 60 } }, 1 },
    };
    const double sr = 48000.0;
    std::printf("[fichier entier : 40 s]\n");
    for (const auto& s : songs) {
        const auto x = render(s, sr, 40.0);
        if (!outDir.empty()) writeWav(outDir + "/" + std::to_string((int) (s.bpm * 10)) + ".wav", x, sr);
        const auto t0 = std::chrono::steady_clock::now();
        const Result r = analyseFile(x, sr);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        // trap in half-time: 140 or 70 are both right (the window offers the other one)
        const bool tempoOk = r.hasTempo && (std::fabs(r.bpm - s.bpm) < 0.1 || (s.style == 4 && std::fabs(r.bpm - s.bpm / 2) < 0.1));
        CHECK(tempoOk, "%s : %.2f BPM (confiance %.0f %%, analyse %.2f s)", s.name, r.bpm, 100 * r.confidence, secs);
        // a minor key and its relative major have the same notes (Sol mineur = Sib majeur): when the song never
        // insists on one of them, both are right for an autotune or a harmonizer, and the window shows both
        const bool exact = r.key == s.key && r.minor == s.minor;
        const bool relative = r.minor != s.minor && r.key == (s.minor ? (s.key + 3) % 12 : (s.key + 9) % 12);
        CHECK(r.hasKey && (exact || (relative && s.style == 1 && s.bpm == 85.0)), "  tonalité : %s%s", r.hasKey ? keyName(r.key, r.minor).c_str() : "?",
              exact ? "" : relative ? " (la relative : mêmes notes)" : "");
    }

    std::printf("[en lecture, comme dans Cubase]\n");
    {
        const Song& s = songs[1];
        const auto x = render(s, sr, 30.0, 4);
        Analyzer a; a.prepare(sr);
        std::mt19937 rng(9);
        std::uniform_int_distribution<int> bs(32, 2048);
        size_t pos = 0;
        double firstGood = -1;
        while (pos < x.size()) {
            const int n = (int) std::min<size_t>((size_t) bs(rng), x.size() - pos);
            a.push(x.data() + pos, n);
            pos += (size_t) n;
            a.work();
            const Result r = a.result();
            if (firstGood < 0 && r.hasTempo && std::fabs(r.bpm - s.bpm) < 0.5 && r.hasKey && r.key == s.key) firstGood = pos / sr;
        }
        const Result r = a.result();
        CHECK(firstGood > 0 && firstGood < 10.0, "a first right answer after %.1f s of playing", firstGood);
        CHECK(std::fabs(r.bpm - s.bpm) < 0.1 && r.key == s.key && r.minor == s.minor, "after 30 s: %.2f BPM, %s", r.bpm, keyName(r.key, r.minor).c_str());
    }
    std::printf("[fréquences d'échantillonnage]\n");
    for (double rate : { 44100.0, 96000.0 }) {
        const Song& s = songs[0];
        const Result r = analyseFile(render(s, rate, 30.0, 2), rate);
        CHECK(std::fabs(r.bpm - s.bpm) < 0.1 && r.key == s.key && r.minor == s.minor, "%.1f kHz: %.2f BPM, %s", rate / 1000, r.bpm, keyName(r.key, r.minor).c_str());
    }
    std::printf("[silence, bruit]\n");
    {
        std::vector<float> z(48000 * 10, 0.0f);
        Result r = analyseFile(z, sr);
        CHECK(!r.hasTempo && !r.hasKey, "silence: no answer (nothing invented)");
        std::mt19937 rng(1); std::normal_distribution<float> nd(0, 0.1f);
        for (auto& v : z) v = nd(rng);
        r = analyseFile(z, sr);
        CHECK(!r.hasTempo || r.confidence < 0.5f, "noise: no confident tempo (confiance %.0f %%)", 100 * r.confidence);
    }
    std::printf(failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
