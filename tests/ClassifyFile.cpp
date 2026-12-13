// Diagnostic Musique Denoise — developer tool: lists the sounds recognised in a WAV file.
//   dmd_classify model.bin in.wav [dump-prefix]
// Prints, every 0.12 s, the sound groups heard (score >= their threshold) and the top class.
// With a dump prefix it also writes the log-mel frames (prefix.logmel.f32, [frames][64]) and the
// 521 scores of each patch (prefix.scores.f32, [patches][521]) to compare with a reference.
#include "../src/dsp/SoundClassifier.h"
#include "TestUtil.h"
#include <chrono>

using namespace dmd;

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: %s model.bin in.wav [dump-prefix]\n", argv[0]); return 2; }
    auto model = loadYamnetModelFile(argv[1]);
    if (model == nullptr) { std::printf("cannot load the model %s\n", argv[1]); return 1; }
    std::vector<std::vector<float>> in; int sr = 0;
    if (! tu::readWav(argv[2], in, sr)) { std::printf("cannot read %s\n", argv[2]); return 1; }
    const size_t n = in[0].size();
    std::vector<float> mono(n, 0.0f);
    for (auto& c : in) for (size_t i = 0; i < n; ++i) mono[i] += c[i] / (float) in.size();

    LogMelFrontEnd fe;
    fe.prepare(sr);
    YamnetRunner net(model);
    std::vector<float> frames, scores(kYamnetClasses), allScores;
    long long patchesDone = 0;
    double netSeconds = 0;
    for (size_t pos = 0; pos < n; pos += 512) {
        const int m = (int) std::min<size_t>(512, n - pos);
        const int f = fe.push(mono.data() + pos, m);
        for (int i = 0; i < f; ++i) frames.insert(frames.end(), fe.frame(i), fe.frame(i) + kMelBands);
        const long long total = (long long) frames.size() / kMelBands;
        while (patchesDone * kPatchHop + kPatchFrames <= total) {
            const float* patch = &frames[(size_t) (patchesDone * kPatchHop) * kMelBands];
            const auto t0 = std::chrono::steady_clock::now();
            net.run(patch, scores.data());
            netSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            allScores.insert(allScores.end(), scores.begin(), scores.end());
            float cat[kNumCategories], voice = 0;
            SoundScene::categoryScores(scores.data(), cat, voice);
            int top = 0;
            for (int k = 1; k < kYamnetClasses; ++k) if (scores[(size_t) k] > scores[(size_t) top]) top = k;
            std::printf("%6.2f s  voice %.2f  top #%d %.2f  ", patchesDone * kPatchHopSeconds, voice, top, scores[(size_t) top]);
            for (int c = 0; c < kNumCategories; ++c)
                if (cat[c] >= kCategories[c].threshold) std::printf(" [%s %.2f]", kCategories[c].id, cat[c]);
            std::printf("\n");
            ++patchesDone;
        }
    }
    std::printf("%lld patches, network %.1f ms per patch\n", patchesDone, 1000.0 * netSeconds / std::max<long long>(1, patchesDone));
    if (argc > 3) {
        const std::string p = argv[3];
        if (std::FILE* f = std::fopen((p + ".logmel.f32").c_str(), "wb")) { std::fwrite(frames.data(), 4, frames.size(), f); std::fclose(f); }
        if (std::FILE* f = std::fopen((p + ".scores.f32").c_str(), "wb")) { std::fwrite(allScores.data(), 4, allScores.size(), f); std::fclose(f); }
    }
    return 0;
}
