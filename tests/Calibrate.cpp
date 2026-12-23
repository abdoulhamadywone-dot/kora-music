// POTAL — what each preset does to real takes: calibrate voice1.wav voice2.wav ... (48 kHz mono 16-bit)
// with -o DIR INDEX...: also writes the processed takes.
#include "../src/dsp/Presets.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
static std::vector<float> rd(const char* f) {
    std::vector<float> v; FILE* h = std::fopen(f, "rb"); if (!h) return v;
    std::fseek(h, 0, SEEK_END); long n = std::ftell(h); std::vector<uint8_t> b((size_t) n); std::fseek(h, 0, SEEK_SET);
    if (std::fread(b.data(), 1, b.size(), h) != b.size()) {} std::fclose(h);
    size_t d = 12; while (d + 8 < b.size() && std::memcmp(&b[d], "data", 4)) { uint32_t l; std::memcpy(&l, &b[d + 4], 4); d += 8 + l; }
    for (size_t i = d + 8; i + 1 < b.size(); i += 2) { int16_t s; std::memcpy(&s, &b[i], 2); v.push_back((float) s / 32768.0f); }
    return v;
}
struct Res { std::vector<float> y; float mid, top, level, voice, spread, sib; };
static float pct(std::vector<float> v, float q) { if (v.empty()) return 0; std::sort(v.begin(), v.end()); return v[(size_t) (q * (float) (v.size() - 1))]; }
static Res go(const std::vector<float>& x, const comp::Params& p) {
    comp::Engine e; e.prepare(48000, 256);
    Res r; r.y.assign(x.size(), 0);
    std::vector<float> gr, vo, lv, r2(256); double a = 0, b = 0, s = 0;
    dees::Svf hs; const auto hc = [] { auto c = dees::Svf::base(dees::Svf::warp(5000, 48000), 1.4142f); c.m0 = 1; c.m1 = -1.4142f; c.m2 = -1; return c; }();
    for (size_t i = 0; i + 256 <= x.size(); i += 256) {
        const float* in[1] = { &x[i] }; float* ou[2] = { &r.y[i], r2.data() };
        e.process(in, 1, ou, 2, 256, p);
        double w = 0, z = 0; for (size_t k = 0; k < 256; ++k) { w += x[i + k] * x[i + k]; z += r.y[i + k] * r.y[i + k]; const float h = hs.process(r.y[i + k], hc); s += h * h; }
        a += w; b += z; vo.push_back(e.voiceDb.load());
        if (10 * std::log10(w / 256 + 1e-12) > -50) { gr.push_back(e.grDb.load()); lv.push_back((float) (10 * std::log10(z / 256 + 1e-12))); }
    }
    r.mid = pct(gr, .5f); r.top = pct(gr, .97f); r.level = (float) (10 * std::log10(b / a)); r.voice = pct(vo, .9f);
    r.spread = pct(lv, .9f) - pct(lv, .3f); r.sib = (float) (10 * std::log10(s / b + 1e-12));
    return r;
}
int main(int c, char** v) {
    std::string dir; std::vector<std::string> files; std::vector<int> idx;
    for (int i = 1; i < c; ++i) { if (!std::strcmp(v[i], "-o")) dir = v[++i]; else if (std::strstr(v[i], ".wav")) files.push_back(v[i]); else idx.push_back(std::atoi(v[i])); }
    std::vector<std::vector<float>> xs; std::vector<float> cal;
    comp::Params off; off.compOn = off.softOn = false; off.model = comp::Moderne;
    for (auto& f : files) {
        xs.push_back(rd(f.c_str())); const auto r = go(xs.back(), off); cal.push_back(comp::kVoiceRef - r.voice);
        std::printf("%-26s voice %.1f dB -> CALER %+.1f dB, spread %.1f, highs %.1f\n", f.c_str(), r.voice, cal.back(), r.spread, r.sib);
    }
    for (int i = 0; i < comp::kNumPresets; ++i) {
        if (!idx.empty() && std::find(idx.begin(), idx.end(), i) == idx.end()) continue;
        std::printf("%2d %-28s", i, comp::kPresets[i].name);
        for (size_t k = 0; k < xs.size(); ++k) {
            auto p = comp::toParams(comp::kPresets[i]); p.calDb = cal[k];
            const auto r = go(xs[k], p);
            std::printf(" | %4.1f/%4.1f lv%+4.1f sp%4.1f hi%5.1f", r.mid, r.top, r.level, r.spread, r.sib);
            if (!dir.empty()) { FILE* h = std::fopen((dir + "/p" + std::to_string(i) + "_" + std::to_string(k) + ".f32").c_str(), "wb"); std::fwrite(r.y.data(), 4, r.y.size(), h); std::fclose(h); }
        }
        std::printf("\n");
    }
}
