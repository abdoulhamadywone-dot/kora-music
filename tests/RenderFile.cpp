// Diagnostic Musique Denoise — developer tool: analyse and clean a WAV file offline.
//   dmd_render in.wav out.wav [side=instrumental.wav] [noise=12] [hum=1] [rumble=70] [bleed=12]
//              [gate=18] [amb=10] [reverb=6] [mode=0|1] [keep=id,id] [removed=1]
// Without any option it analyses the file, prints the diagnostic and removes what was found.
#include "../src/dsp/Engine.h"
#include "TestUtil.h"
#include <map>

using namespace dmd;

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: %s in.wav out.wav [key=value ...]\n", argv[0]); return 2; }
    std::vector<std::vector<float>> in, side; int sr = 0, ssr = 0;
    if (! tu::readWav(argv[1], in, sr)) { std::printf("cannot read %s\n", argv[1]); return 1; }
    std::map<std::string, std::string> kv;
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        const size_t eq = a.find('=');
        if (eq != std::string::npos) kv[a.substr(0, eq)] = a.substr(eq + 1);
    }
    if (kv.count("side") && (! tu::readWav(kv["side"].c_str(), side, ssr) || ssr != sr)) {
        std::printf("cannot use side-chain %s\n", kv["side"].c_str()); return 1;
    }
    const int nc = (int) std::min<size_t>(2, in.size());
    in.resize((size_t) nc);
    const size_t n0 = in[0].size();
    // room for the latency at the end (the tail comes out after the input has ended)
    const size_t n = n0 + (size_t) (2.0 * sr);
    for (auto& c : in) c.resize(n, 0.0f);
    for (auto& s : side) s.resize(n, 0.0f);
    Engine e;
#ifdef DMD_MODEL_FILE
    e.setModel(loadYamnetModelFile(DMD_MODEL_FILE));
#endif
    e.prepare(sr, nc);
    auto pass = [&](const Params& p, std::vector<std::vector<float>>& out) {
        out = in;
        std::vector<float*> io((size_t) nc);
        std::vector<const float*> sp(side.size());
        for (size_t pos = 0; pos < n; pos += 512) {
            const int m = (int) std::min<size_t>(512, n - pos);
            for (int c = 0; c < nc; ++c) io[(size_t) c] = out[(size_t) c].data() + pos;
            for (size_t s = 0; s < side.size(); ++s) sp[s] = side[s].data() + pos;
            Params q = p;
            q.offline = true;
            e.setParams(q);
            e.process(io.data(), nc, sp.empty() ? nullptr : sp.data(), (int) sp.size(), m);
        }
    };
    std::vector<std::vector<float>> out;
    e.startAnalysis();
    Params first;
    if (kv.count("mode")) first.lookMode = std::stoi(kv["mode"]);
    pass(first, out);
    e.stopAnalysis();
    { float z = 0; float* io[1] = { &z }; e.process(io, 1, nullptr, 0, 1); }
    const Report r = e.getReport();
    std::printf("analysed %.1f s  valid %d  lead %.1f dBFS  background %.1f dBFS\n", r.seconds, r.valid, r.leadDb, r.backgroundDb);
    std::printf("  air/hiss        %s  %.1f dBFS\n", r.noiseFound ? "FOUND" : "-    ", r.noiseDb);
    std::printf("  mains hum       %s  %.0f Hz %.1f dBFS (+%.1f dB)\n", r.humFound ? "FOUND" : "-    ", r.humHz, r.humDb, r.humAboveDb);
    std::printf("  rumble          %s  %.1f dBFS\n", r.rumbleFound ? "FOUND" : "-    ", r.rumbleDb);
    std::printf("  headphone bleed %s  %.1f dBFS (side-chain %d, cancelled %.1f dB, music in gaps %d)\n",
                r.bleedFound ? "FOUND" : "-    ", r.bleedDb, r.sidechain, r.bleedCancelDb, r.musicInGaps);
    std::printf("  voices around   %s  %.1f dBFS in %.0f%% of the silences\n", r.ambienceFound ? "FOUND" : "-    ", r.ambienceDb, r.ambiencePercent);
    std::printf("  lead/background boundary %.1f dBFS\n", r.gateThresholdDb);
    std::printf("  background under the voice %s (%.1f dB below the lead)\n", r.ambUnderFound ? "FOUND" : "-    ", r.ambUnderDb);
    std::printf("  room echo       %s  decay %.2f s\n", r.reverbFound ? "FOUND" : "-    ", r.rt60);
    const SceneReport sc = e.getScene();
    std::printf("  sounds heard (%.1f s, recogniser %s):", sc.seconds, sc.model ? "on" : "OFF");
    for (int c = 0; c < kNumCategories; ++c)
        if (sc.heard(c)) std::printf(" %s(%d, %.2f, last %.1f s)", kCategories[c].id, sc.count[c], sc.best[c], sc.lastSeconds[c]);
    std::printf("\n");
    std::printf("  (silences: steady background %.1f dBFS, active %.0f%%, top end moving %.2f dB, midrange %.2f dB,"
                " flatness %.1f dB (moving parts %.1f dB), below 60 Hz %+.1f dB vs 60-250 Hz)\n", r.noiseDb, r.ambiencePercent, r.hfFlux,
                r.midFlux, r.flatnessDb, r.activeFlatnessDb, r.rumbleAboveDb);
    e.reset();
    Params p;
    const bool manual = kv.count("noise") || kv.count("hum") || kv.count("rumble") || kv.count("bleed") || kv.count("gate")
                     || kv.count("amb") || kv.count("reverb");
    if (manual) {
        if (kv.count("noise")) { p.noiseOn = true; p.noiseDb = std::stof(kv["noise"]); }
        if (kv.count("hum")) { p.humOn = true; p.humMode = std::stoi(kv["hum"]) == 60 ? 2 : (std::stoi(kv["hum"]) == 50 ? 1 : 0); }
        if (kv.count("rumble")) { p.rumbleOn = true; p.rumbleHz = std::stof(kv["rumble"]); }
        if (kv.count("bleed")) { p.bleedOn = true; p.bleedDb = std::stof(kv["bleed"]); }
        if (kv.count("gate")) { p.gateOn = true; p.gateDb = std::stof(kv["gate"]); }
        if (kv.count("amb")) { p.ambOn = true; p.ambDb = std::stof(kv["amb"]); }
        if (kv.count("reverb")) { p.reverbOn = true; p.reverbDb = std::stof(kv["reverb"]); }
    } else {
        p.noiseOn = r.noiseFound; p.humOn = r.humFound; p.rumbleOn = r.rumbleFound;
        p.bleedOn = r.bleedFound && r.sidechain; p.gateOn = r.ambienceFound || (r.bleedFound && ! r.sidechain);
        p.ambOn = r.ambUnderFound; p.reverbOn = r.reverbFound;
        bool heard = false;
        for (int c = 0; c < kNumCategories; ++c) heard = heard || sc.heard(c);
        p.gateOn = p.gateOn || heard;
    }
    if (kv.count("mode")) p.lookMode = std::stoi(kv["mode"]);
    if (kv.count("keep")) {
        std::string list = kv["keep"] + ",";
        for (size_t a = 0, b; (b = list.find(',', a)) != std::string::npos; a = b + 1) {
            const int c = categoryIndex(list.substr(a, b - a).c_str());
            if (c >= 0) p.removeMask &= ~(1u << c);
        }
    }
    p.listenRemoved = kv.count("removed") && kv["removed"] == "1";
    pass(p, out);
    const int L = e.latencySamples();
    for (auto& c : out) { c.erase(c.begin(), c.begin() + std::min<size_t>((size_t) L, c.size())); c.resize(n0, 0.0f); }
    tu::writeWav(argv[2], out, sr);
    std::printf("wrote %s (noise %d, hum %d, rumble %d, bleed %d, gate %d, background %d, echo %d, mode %s, latency %d)\n", argv[2],
                p.noiseOn, p.humOn, p.rumbleOn, p.bleedOn, p.gateOn, p.ambOn, p.reverbOn, p.lookMode == 0 ? "mixage" : "direct", L);
    return 0;
}
