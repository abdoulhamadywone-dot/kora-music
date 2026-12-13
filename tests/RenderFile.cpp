// KoraVox — offline renderer for real recordings (developer tool, not shipped).
//
//   koravox_render in.wav out.wav [key=value ...]
//
// Processes a WAV file (mono or stereo, 16/24-bit PCM or 32-bit float) through the engine with
// the given parameters, writes a 16-bit stereo WAV (latency compensated) and prints timing
// statistics, including the slowest audio callback, which is what causes crackles in a host.
//
// Parameters (all optional):
//   block=128  key=0..11  scale=0..12  mode=0..3 (scale/chord/fixed/midi)  root=0..11 chord=0..13
//   corr=0..1  retune=ms  pitch=semis  formant=semis  lead=dB  leadmute=0/1
//   v1..v6=interval (enables the voice)  v1db=-6  v1pan=0  harm=dB  snap=0..1  humanize=0..1
//   double=dB  reverb=0..1  echo=0..1  comp=0/1  mix=0..1
//   smooth=0..1 finesse=0..1 leveler=0..1 velvet=0..1 smoothon/eqon/spaceon=0/1  (since 1.4.0)
//   (and any extra engine parameter the build supports, see apply() below)
#include "../src/dsp/Engine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

using namespace koravox;

static bool readWav(const char* path, std::vector<std::vector<float>>& ch, int& sr) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    char id[4]; uint32_t sz;
    if (std::fread(id, 1, 4, f) != 4 || std::memcmp(id, "RIFF", 4)) { std::fclose(f); return false; }
    if (std::fread(&sz, 4, 1, f) != 1 || std::fread(id, 1, 4, f) != 4) { std::fclose(f); return false; }
    int fmt = 0, nch = 0, bits = 0;
    std::vector<uint8_t> data;
    while (std::fread(id, 1, 4, f) == 4 && std::fread(&sz, 4, 1, f) == 1) {
        if (!std::memcmp(id, "fmt ", 4)) {
            std::vector<uint8_t> b(std::max<uint32_t>(sz, 16));
            if (std::fread(b.data(), 1, sz, f) != sz) break;
            fmt = b[0] | (b[1] << 8); nch = b[2] | (b[3] << 8);
            sr = (int) (b[4] | (b[5] << 8) | (b[6] << 16) | ((uint32_t) b[7] << 24));
            bits = b[14] | (b[15] << 8);
            if (fmt == 0xFFFE && sz >= 26) fmt = b[24] | (b[25] << 8);
        } else if (!std::memcmp(id, "data", 4)) {
            data.resize(sz);
            data.resize(std::fread(data.data(), 1, sz, f));
        } else {
            std::fseek(f, (long) (sz + (sz & 1)), SEEK_CUR);
        }
    }
    std::fclose(f);
    if (nch < 1 || data.empty()) return false;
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

static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    uint32_t n = (uint32_t) L.size(), dataBytes = n * 4;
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

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: %s in.wav out.wav [key=value ...]\n", argv[0]); return 2; }
    std::vector<std::vector<float>> in; int sr = 0;
    if (!readWav(argv[1], in, sr)) { std::printf("cannot read %s\n", argv[1]); return 1; }

    std::map<std::string, float> kv;
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        auto eq = a.find('=');
        if (eq != std::string::npos) kv[a.substr(0, eq)] = std::strtof(a.c_str() + eq + 1, nullptr);
    }
    auto get = [&](const char* k, float d) { auto it = kv.find(k); return it == kv.end() ? d : it->second; };

    EngineParams p;
    p.key = (int) get("key", 0);
    p.scale = (Scale) (int) get("scale", 0);
    p.mode = (HarmonyMode) (int) get("mode", 0);
    p.chordRoot = (int) get("root", 0);
    p.chord = (ChordType) (int) get("chord", 0);
    p.correction = get("corr", 0);
    p.retuneMs = get("retune", 50);
    p.leadPitch = get("pitch", 0);
    p.leadFormant = get("formant", 0);
    p.leadLevelDb = get("lead", 0);
    p.leadMute = get("leadmute", 0) > 0.5f;
    p.harmonyLevelDb = get("harm", 0);
    p.harmonySnap = get("snap", 0.5f);
    p.humanize = get("humanize", 0.4f);
    p.doubleLevelDb = get("double", -60);
    p.reverbMix = get("reverb", 0);
    p.echoMix = get("echo", 0);
    p.compOn = get("comp", 1) > 0.5f;
    p.mix = get("mix", 1);
    p.tuneHumanize = get("human", 0);
    p.flexTune = get("flex", 0);
    p.vibrato = get("vib", 1);
    p.sibilanceGate = get("sib", 0.7f);
    p.glideMs = get("glide", 40);
    p.smoothAmount = get("smooth", 0);       // Lissage 0..1
    p.smoothFinesse = get("finesse", 0.5f);
    p.leveler = get("leveler", 0);           // Niveleur 0..1
    p.velvet = get("velvet", 0);             // Velours 0..1
    p.smoothOn = get("smoothon", 1) > 0.5f;
    p.eqOn = get("eqon", 1) > 0.5f;
    p.spaceOn = get("spaceon", 1) > 0.5f;
    for (int v = 0; v < kNumVoices; ++v) {
        std::string k = "v" + std::to_string(v + 1);
        if (kv.count(k)) {
            p.voices[(size_t) v].on = true;
            p.voices[(size_t) v].interval = (int) kv[k];
            p.voices[(size_t) v].levelDb = get((k + "db").c_str(), -6);
            p.voices[(size_t) v].pan = get((k + "pan").c_str(), v % 2 ? 0.5f : -0.5f);
            p.voices[(size_t) v].formant = get((k + "formant").c_str(), 0);
        }
    }

    const int block = (int) get("block", 128);
    Engine e;
    e.prepare(sr, block);
    const int lat = e.getLatencySamples();
    const size_t frames = in[0].size();
    const size_t total = frames + (size_t) lat;
    std::vector<float> L(total), R(total), bl((size_t) block), br((size_t) block), il((size_t) block), ir((size_t) block);
    std::vector<double> cb;
    cb.reserve(total / (size_t) block + 1);
    for (size_t pos = 0; pos < total; pos += (size_t) block) {
        int n = (int) std::min<size_t>((size_t) block, total - pos);
        for (int i = 0; i < n; ++i) {
            size_t k = pos + (size_t) i;
            il[(size_t) i] = k < frames ? in[0][k] : 0.0f;
            ir[(size_t) i] = k < frames ? in[in.size() > 1 ? 1 : 0][k] : 0.0f;
        }
        const float* ins[2] = { il.data(), ir.data() };
        float* outs[2] = { bl.data(), br.data() };
        auto t0 = std::chrono::steady_clock::now();
        e.process(ins, (int) in.size() > 1 ? 2 : 1, outs, 2, n, p, nullptr, 0);
        cb.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        std::memcpy(L.data() + pos, bl.data(), sizeof(float) * (size_t) n);
        std::memcpy(R.data() + pos, br.data(), sizeof(float) * (size_t) n);
    }
    // latency compensation
    L.erase(L.begin(), L.begin() + lat); R.erase(R.begin(), R.begin() + lat);
    writeWav(argv[2], L, R, sr);

    double sum = 0, mx = 0;
    for (double t : cb) { sum += t; mx = std::max(mx, t); }
    std::vector<double> s = cb; std::sort(s.begin(), s.end());
    const double budget = (double) block / sr;
    const double p999 = s[std::min(s.size() - 1, (size_t) (0.999 * (double) s.size()))];
    float peak = 0; bool finite = true;
    for (size_t i = 0; i < L.size(); ++i) {
        if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
        peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
    }
    std::printf("late grains %d | ", e.lateGrains());
    std::printf("latency %d samples (%.1f ms) | block %d | avg CPU %.1f %% | p99.9 callback %.1f %% | worst callback %.1f %% of budget | peak %.3f | %s\n",
                lat, 1000.0 * lat / sr, block, 100.0 * sum / ((double) frames / sr), 100.0 * p999 / budget,
                100.0 * mx / budget, peak, finite ? "finite" : "NON-FINITE");
    return 0;
}
