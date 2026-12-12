// Diagnostic Musique Denoise — developer tool: analyse and clean a WAV file offline.
//   dmd_render in.wav out.wav [side=instrumental.wav] [noise=12] [hum=1] [rumble=70] [bleed=12]
//              [gate=18] [removed=1] [analyse=1]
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
    const size_t n = in[0].size();
    for (auto& s : side) s.resize(n, 0.0f);
    Engine e; e.prepare(sr, nc);
    auto pass = [&](const Params& p, std::vector<std::vector<float>>& out) {
        out = in;
        std::vector<float*> io((size_t) nc);
        std::vector<const float*> sp(side.size());
        for (size_t pos = 0; pos < n; pos += 512) {
            const int m = (int) std::min<size_t>(512, n - pos);
            for (int c = 0; c < nc; ++c) io[(size_t) c] = out[(size_t) c].data() + pos;
            for (size_t s = 0; s < side.size(); ++s) sp[s] = side[s].data() + pos;
            e.setParams(p);
            e.process(io.data(), nc, sp.empty() ? nullptr : sp.data(), (int) sp.size(), m);
        }
    };
    std::vector<std::vector<float>> out;
    e.startAnalysis();
    pass(Params(), out);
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
    std::printf("  (silences: steady background %.1f dBFS, active %.0f%%, top end moving %.2f dB, midrange %.2f dB,"
                " flatness %.1f dB (moving parts %.1f dB), below 60 Hz %+.1f dB vs 60-250 Hz)\n", r.noiseDb, r.ambiencePercent, r.hfFlux,
                r.midFlux, r.flatnessDb, r.activeFlatnessDb, r.rumbleAboveDb);
    e.reset();
    Params p;
    const bool manual = kv.count("noise") || kv.count("hum") || kv.count("rumble") || kv.count("bleed") || kv.count("gate");
    if (manual) {
        if (kv.count("noise")) { p.noiseOn = true; p.noiseDb = std::stof(kv["noise"]); }
        if (kv.count("hum")) { p.humOn = true; p.humMode = std::stoi(kv["hum"]) == 60 ? 2 : (std::stoi(kv["hum"]) == 50 ? 1 : 0); }
        if (kv.count("rumble")) { p.rumbleOn = true; p.rumbleHz = std::stof(kv["rumble"]); }
        if (kv.count("bleed")) { p.bleedOn = true; p.bleedDb = std::stof(kv["bleed"]); }
        if (kv.count("gate")) { p.gateOn = true; p.gateDb = std::stof(kv["gate"]); }
    } else {
        p.noiseOn = r.noiseFound; p.humOn = r.humFound; p.rumbleOn = r.rumbleFound;
        p.bleedOn = r.bleedFound && r.sidechain; p.gateOn = r.ambienceFound || (r.bleedFound && ! r.sidechain);
    }
    p.listenRemoved = kv.count("removed") && kv["removed"] == "1";
    pass(p, out);
    const int L = e.latencySamples();
    for (auto& c : out) { c.erase(c.begin(), c.begin() + std::min<size_t>((size_t) L, c.size())); c.resize(n, 0.0f); }
    tu::writeWav(argv[2], out, sr);
    std::printf("wrote %s (noise %d, hum %d, rumble %d, bleed %d, gate %d)\n", argv[2], p.noiseOn, p.humOn, p.rumbleOn, p.bleedOn, p.gateOn);
    return 0;
}
