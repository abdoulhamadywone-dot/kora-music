// Diagnostic Musique Denoise — sound recognition (see SoundClassifier.h)
#include "SoundClassifier.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dmd {

static constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------ model file
namespace {
struct Reader {
    const unsigned char* p; size_t left;
    bool take(void* dst, size_t n) {
        if (n > left) return false;
        std::memcpy(dst, p, n); p += n; left -= n; return true;
    }
};
// int8 weights + one float scale per output channel + one float bias per output channel.
// outer = number of rows, inner = row length; perRow: the scale indexes rows (else columns).
bool readLayer(Reader& r, int rows, int cols, bool scalePerRow, std::vector<float>& w, std::vector<float>& bias) {
    std::vector<signed char> q((size_t) rows * (size_t) cols);
    const int nOut = scalePerRow ? rows : cols;
    std::vector<float> scale((size_t) nOut);
    bias.resize((size_t) nOut);
    if (! r.take(q.data(), q.size()) || ! r.take(scale.data(), scale.size() * 4) || ! r.take(bias.data(), bias.size() * 4))
        return false;
    w.resize(q.size());
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < cols; ++j)
            w[(size_t) i * (size_t) cols + (size_t) j] = (float) q[(size_t) i * (size_t) cols + (size_t) j] * scale[(size_t) (scalePerRow ? i : j)];
    for (float v : bias) if (! std::isfinite(v)) return false;
    return true;
}
const int kDefs[13][2] = { { 1, 64 }, { 2, 128 }, { 1, 128 }, { 2, 256 }, { 1, 256 }, { 2, 512 }, { 1, 512 },
                           { 1, 512 }, { 1, 512 }, { 1, 512 }, { 1, 512 }, { 2, 1024 }, { 1, 1024 } };
} // namespace

std::shared_ptr<const YamnetModel> loadYamnetModel(const void* data, size_t size) {
    if (data == nullptr || size < 16 || std::memcmp(data, "DMDYAMN1", 8) != 0) return nullptr;
    Reader r { (const unsigned char*) data + 8, size - 8 };
    unsigned int version = 0, classes = 0;
    r.take(&version, 4);
    r.take(&classes, 4);
    if (version != 1 || classes != (unsigned) kYamnetClasses) return nullptr;
    auto m = std::make_shared<YamnetModel>();
    if (! readLayer(r, 32, 9, true, m->w1, m->b1)) return nullptr;
    int C = 32;
    for (const auto& d : kDefs) {
        YamnetModel::Separable s;
        s.C = C; s.F = d[1]; s.stride = d[0];
        std::vector<float> dw;
        if (! readLayer(r, C, 9, true, dw, s.dwb)) return nullptr;
        s.dw.resize(dw.size());
        for (int c = 0; c < C; ++c)                    // [C][9] -> [9][C]
            for (int t = 0; t < 9; ++t) s.dw[(size_t) t * (size_t) C + (size_t) c] = dw[(size_t) c * 9 + (size_t) t];
        if (! readLayer(r, C, s.F, false, s.pw, s.pwb)) return nullptr;
        m->layers.push_back(std::move(s));
        C = d[1];
    }
    if (! readLayer(r, 1024, kYamnetClasses, false, m->wl, m->bl)) return nullptr;
    if (r.left != 0) return nullptr;
    return m;
}

std::shared_ptr<const YamnetModel> loadYamnetModelFile(const char* path) {
    std::FILE* f = std::fopen(path, "rb");
    if (f == nullptr) return nullptr;
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) d.insert(d.end(), buf, buf + n);
    std::fclose(f);
    return loadYamnetModel(d.data(), d.size());
}

// ------------------------------------------------------------------ network
YamnetRunner::YamnetRunner(std::shared_ptr<const YamnetModel> m) : model(std::move(m)) {
    a.assign(48 * 32 * 64, 0.0f);
    b.assign(48 * 32 * 64, 0.0f);
    emb.assign(1024, 0.0f);
}

namespace {
// TensorFlow "same" padding for a 3x3 kernel
inline void samePad(int n, int stride, int& out, int& before) {
    out = (n + stride - 1) / stride;
    const int total = std::max((out - 1) * stride + 3 - n, 0);
    before = total / 2;
}
} // namespace

void YamnetRunner::run(const float* patch, float* scores) {
    const YamnetModel& m = *model;
    // ---- layer 1: conv 3x3 stride 2, 1 -> 32, ReLU
    int H = kPatchFrames, W = kMelBands, Ho, Wo, pt, pl;
    samePad(H, 2, Ho, pt);
    samePad(W, 2, Wo, pl);
    for (int oy = 0; oy < Ho; ++oy)
        for (int ox = 0; ox < Wo; ++ox) {
            float* o = &a[((size_t) oy * (size_t) Wo + (size_t) ox) * 32];
            for (int f = 0; f < 32; ++f) o[f] = m.b1[(size_t) f];
            for (int ky = 0; ky < 3; ++ky) {
                const int iy = oy * 2 + ky - pt;
                if (iy < 0 || iy >= H) continue;
                for (int kx = 0; kx < 3; ++kx) {
                    const int ix = ox * 2 + kx - pl;
                    if (ix < 0 || ix >= W) continue;
                    const float v = patch[(size_t) iy * (size_t) W + (size_t) ix];
                    const float* w = &m.w1[(size_t) (ky * 3 + kx)];
                    for (int f = 0; f < 32; ++f) o[f] += v * w[(size_t) f * 9];
                }
            }
            for (int f = 0; f < 32; ++f) o[f] = std::max(o[f], 0.0f);
        }
    H = Ho; W = Wo;
    float* x = a.data();
    float* y = b.data();
    // ---- 13 separable blocks
    for (const auto& L : m.layers) {
        const int C = L.C, F = L.F, s = L.stride;
        samePad(H, s, Ho, pt);
        samePad(W, s, Wo, pl);
        // depthwise 3x3 (+ folded batch norm) + ReLU -> y
        for (int oy = 0; oy < Ho; ++oy)
            for (int ox = 0; ox < Wo; ++ox) {
                float* o = y + ((size_t) oy * (size_t) Wo + (size_t) ox) * (size_t) C;
                std::copy(L.dwb.begin(), L.dwb.end(), o);
                for (int ky = 0; ky < 3; ++ky) {
                    const int iy = oy * s + ky - pt;
                    if (iy < 0 || iy >= H) continue;
                    for (int kx = 0; kx < 3; ++kx) {
                        const int ix = ox * s + kx - pl;
                        if (ix < 0 || ix >= W) continue;
                        const float* in = x + ((size_t) iy * (size_t) W + (size_t) ix) * (size_t) C;
                        const float* w = &L.dw[(size_t) (ky * 3 + kx) * (size_t) C];
                        for (int c = 0; c < C; ++c) o[c] += in[c] * w[c];
                    }
                }
                for (int c = 0; c < C; ++c) o[c] = std::max(o[c], 0.0f);
            }
        // pointwise 1x1 (+ folded batch norm) + ReLU -> x (4 pixels share each weight row)
        const int Pn = Ho * Wo;
        int p = 0;
        for (; p + 4 <= Pn; p += 4) {
            float* o0 = x + (size_t) p * (size_t) F;
            float* o1 = o0 + F; float* o2 = o1 + F; float* o3 = o2 + F;
            for (int f = 0; f < F; ++f) o0[f] = o1[f] = o2[f] = o3[f] = L.pwb[(size_t) f];
            const float* i0 = y + (size_t) p * (size_t) C;
            const float* i1 = i0 + C; const float* i2 = i1 + C; const float* i3 = i2 + C;
            for (int c = 0; c < C; ++c) {
                const float* w = &L.pw[(size_t) c * (size_t) F];
                const float v0 = i0[c], v1 = i1[c], v2 = i2[c], v3 = i3[c];
                for (int f = 0; f < F; ++f) {
                    const float wf = w[f];
                    o0[f] += v0 * wf; o1[f] += v1 * wf; o2[f] += v2 * wf; o3[f] += v3 * wf;
                }
            }
            for (int f = 0; f < 4 * F; ++f) o0[f] = std::max(o0[f], 0.0f);
        }
        for (; p < Pn; ++p) {
            float* o = x + (size_t) p * (size_t) F;
            for (int f = 0; f < F; ++f) o[f] = L.pwb[(size_t) f];
            const float* in = y + (size_t) p * (size_t) C;
            for (int c = 0; c < C; ++c) {
                const float* w = &L.pw[(size_t) c * (size_t) F];
                const float v = in[c];
                for (int f = 0; f < F; ++f) o[f] += v * w[f];
            }
            for (int f = 0; f < F; ++f) o[f] = std::max(o[f], 0.0f);
        }
        H = Ho; W = Wo;
    }
    // ---- global average, logits, sigmoid
    const int Pn = H * W;
    std::fill(emb.begin(), emb.end(), 0.0f);
    for (int p = 0; p < Pn; ++p)
        for (int c = 0; c < 1024; ++c) emb[(size_t) c] += x[(size_t) p * 1024 + (size_t) c];
    for (float& v : emb) v /= (float) Pn;
    for (int k = 0; k < kYamnetClasses; ++k) scores[k] = m.bl[(size_t) k];
    for (int c = 0; c < 1024; ++c) {
        const float v = emb[(size_t) c];
        if (v == 0.0f) continue;
        const float* w = &m.wl[(size_t) c * kYamnetClasses];
        for (int k = 0; k < kYamnetClasses; ++k) scores[k] += v * w[k];
    }
    for (int k = 0; k < kYamnetClasses; ++k) scores[k] = 1.0f / (1.0f + std::exp(-scores[k]));
}

// ------------------------------------------------------------------ front end
static double besselI0(double x) {
    double s = 1.0, t = 1.0;
    for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
    return s;
}

void LogMelFrontEnd::prepare(double inputRate) {
    rate = inputRate;
    step = rate / 16000.0;
    // anti-alias low-pass at 7.6 kHz (the mel bands stop at 7.5 kHz), 10 zero crossings a side
    const double fcHz = std::min(7600.0, 0.475 * std::min(rate, 16000.0));
    const double fc = fcHz / rate;                         // cycles per input sample
    halfWidth = (int) std::ceil(10.0 / (2.0 * fc));
    table.assign((size_t) (halfWidth * tableRes + 2), 0.0f);
    const double beta = 7.0, i0b = besselI0(beta);
    for (size_t i = 0; i < table.size(); ++i) {
        const double d = (double) i / tableRes;
        if (d >= halfWidth) continue;
        const double xx = 2.0 * fc * d;
        const double sinc = xx == 0.0 ? 1.0 : std::sin(kPi * xx) / (kPi * xx);
        const double r = d / halfWidth;
        table[i] = (float) (2.0 * fc * sinc * besselI0(beta * std::sqrt(1.0 - r * r)) / i0b);
    }
    fft.init(512);
    win.assign(400, 0.0f);
    for (int n = 0; n < 400; ++n) win[(size_t) n] = (float) (0.5 - 0.5 * std::cos(2.0 * kPi * n / 400.0));
    frameBuf.assign(512, 0.0f);
    spec.assign(257, cpx());
    // HTK mel matrix, as YAMNet builds it (bin 0 left out)
    auto hz2mel = [](double f) { return 1127.0 * std::log(1.0 + f / 700.0); };
    mel.assign(257 * kMelBands, 0.0f);
    melLo.assign(kMelBands, 257);
    melHi.assign(kMelBands, 0);
    const double mLo = hz2mel(125.0), mHi = hz2mel(7500.0);
    for (int b = 0; b < kMelBands; ++b) {
        const double lo = mLo + (mHi - mLo) * b / (kMelBands + 1);
        const double ce = mLo + (mHi - mLo) * (b + 1) / (kMelBands + 1);
        const double up = mLo + (mHi - mLo) * (b + 2) / (kMelBands + 1);
        for (int k = 1; k <= 256; ++k) {
            const double mk = hz2mel(k * 8000.0 / 256.0);
            const double w = std::max(0.0, std::min((mk - lo) / (ce - lo), (up - mk) / (up - ce)));
            if (w <= 0.0) continue;
            mel[(size_t) k * kMelBands + (size_t) b] = (float) w;
            melLo[(size_t) b] = std::min(melLo[(size_t) b], k);
            melHi[(size_t) b] = std::max(melHi[(size_t) b], k);
        }
    }
    reset();
}

void LogMelFrontEnd::reset() {
    in.assign((size_t) halfWidth, 0.0f);       // silence before the start
    inBase = -halfWidth;
    nextT = 0.0;
    s16.assign(4096, 0.0f);
    s16Count = 0;
    out.clear();
    outLevel.clear();
}

int LogMelFrontEnd::push(const float* mono, int n) {
    out.clear();
    outLevel.clear();
    in.insert(in.end(), mono, mono + n);
    resampleAvailable();
    return (int) outLevel.size();
}

void LogMelFrontEnd::resampleAvailable() {
    const long long avail = inBase + (long long) in.size();      // input known up to avail - 1
    while (true) {
        const long long i0 = (long long) std::floor(nextT);
        if (i0 + halfWidth >= avail) break;
        const double frac = nextT - (double) i0;
        double acc = 0.0;
        for (int j = -halfWidth + 1; j <= halfWidth; ++j) {
            const double d = std::fabs((double) j - frac);
            const double u = d * tableRes;
            const int iu = (int) u;
            if (iu + 1 >= (int) table.size()) continue;
            const float kv = table[(size_t) iu] + (float) (u - iu) * (table[(size_t) iu + 1] - table[(size_t) iu]);
            acc += kv * in[(size_t) (i0 + j - inBase)];
        }
        if ((size_t) s16Count == s16.size()) s16.resize(s16.size() * 2);
        s16[(size_t) s16Count++] = (float) acc;
        nextT += step;
        if (s16Count >= 400) analyseAvailable();
    }
    // forget the input the filter no longer needs
    const long long keepFrom = (long long) std::floor(nextT) - halfWidth - 2;
    if (keepFrom > inBase + 8192) {
        in.erase(in.begin(), in.begin() + (keepFrom - inBase));
        inBase = keepFrom;
    }
}

void LogMelFrontEnd::analyseAvailable() {
    while (s16Count >= 400) {
        for (int n = 0; n < 400; ++n) frameBuf[(size_t) n] = s16[(size_t) n] * win[(size_t) n];
        std::fill(frameBuf.begin() + 400, frameBuf.end(), 0.0f);
        fft.forward(frameBuf.data(), spec.data());
        float mag[257];
        double band = 0.0;
        for (int k = 0; k <= 256; ++k) {
            const float p2 = norm2(spec[(size_t) k]);
            mag[k] = std::sqrt(p2);
            const double f = k * 31.25;
            if (f >= 125.0 && f <= 7500.0) band += p2;
        }
        const size_t o = out.size();
        out.resize(o + kMelBands);
        for (int b = 0; b < kMelBands; ++b) {
            double s = 0.0;
            for (int k = melLo[(size_t) b]; k <= melHi[(size_t) b]; ++k) s += (double) mag[k] * mel[(size_t) k * kMelBands + (size_t) b];
            out[o + (size_t) b] = (float) std::log(s + 0.001);
        }
        const double ms = 2.0 * band / (512.0 * 150.0);
        outLevel.push_back((float) (10.0 * std::log10(std::max(ms, 1.0e-30))));
        std::memmove(s16.data(), s16.data() + 160, sizeof(float) * (size_t) (s16Count - 160));
        s16Count -= 160;
    }
}

// ------------------------------------------------------------------ scene
SoundScene::SoundScene() {
    for (auto& s : slots) s.patch.assign((size_t) kPatchFrames * kMelBands, 0.0f);
    scores.assign(kYamnetClasses, 0.0f);
}

SoundScene::~SoundScene() { stopWorker(); }

void SoundScene::setModel(std::shared_ptr<const YamnetModel> m) {
    stopWorker();
    model = std::move(m);
    runner = model != nullptr ? std::make_unique<YamnetRunner>(model) : nullptr;
}

void SoundScene::stopWorker() {
    running.store(false);
    if (worker.joinable()) worker.join();
}

void SoundScene::prepare(double inputRate) {
    fe.prepare(inputRate);
    hist.assign((size_t) kPatchFrames * kMelBands, 0.0f);
    histGap.assign((size_t) kPatchFrames, 0);
    reset();
    if (model != nullptr && ! running.load()) {
        running.store(true);
        worker = std::thread([this] { workerLoop(); });
    }
}

void SoundScene::reset() {
    fe.reset();
    histFrames = 0;
    framesTotal = 0;
    sinceLastPatch = 0;
    generation.fetch_add(1);
    resRead.store(resWrite.load());        // the audio thread owns resRead
}

void SoundScene::categoryScores(const float* sc, float* cat, float& voice) {
    for (int c = 0; c < kNumCategories; ++c) {
        float m = 0.0f;
        for (int i = 0; i < 24 && kCategories[c].classes[i] >= 0; ++i) m = std::max(m, sc[kCategories[c].classes[i]]);
        cat[c] = m;
    }
    voice = 0.0f;
    for (int i = 0; kVoiceClasses[i] >= 0; ++i) voice = std::max(voice, sc[kVoiceClasses[i]]);
    // "other animals" only when no particular animal is recognised (the generic classes
    // "Animal", "Livestock" fire together with the sheep, the dog...)
    static const int generic = categoryIndex("animals");
    static const int specific[] = { categoryIndex("sheep"), categoryIndex("cattle"), categoryIndex("poultry"), categoryIndex("dogs"),
                                    categoryIndex("cats"), categoryIndex("horses"), categoryIndex("birds"), categoryIndex("insects") };
    for (int c : specific)
        if (c >= 0 && generic >= 0 && cat[c] >= std::max(kCategories[c].threshold, 0.5f * cat[generic])) { cat[generic] = 0.0f; break; }
}

void SoundScene::push(const float* mono, int n, float boundaryDb, bool offline) {
    if (model == nullptr || fe.inputRate() <= 0) return;
    const int frames = fe.push(mono, n);
    for (int i = 0; i < frames; ++i) {
        const int row = (int) (framesTotal % kPatchFrames);
        std::copy(fe.frame(i), fe.frame(i) + kMelBands, hist.begin() + (size_t) row * kMelBands);
        histGap[(size_t) row] = fe.frameLevelDb(i) < boundaryDb ? 1 : 0;
        ++framesTotal;
        histFrames = std::min(histFrames + 1, kPatchFrames);
        if (++sinceLastPatch < hopFrames && framesTotal != kPatchFrames) continue;
        if (histFrames < kPatchFrames) continue;
        sinceLastPatch = 0;
        // a patch of the last 96 frames, oldest first
        const int w = slotWrite.load(std::memory_order_relaxed);
        if (w - slotRead.load(std::memory_order_acquire) >= kSlots) { ++droppedPatches; continue; }
        Slot& s = slots[w % kSlots];
        int gaps = 0;
        for (int r = 0; r < kPatchFrames; ++r) {
            const int src = (int) ((framesTotal + r) % kPatchFrames);
            std::copy(hist.begin() + (size_t) src * kMelBands, hist.begin() + (size_t) (src + 1) * kMelBands,
                      s.patch.begin() + (size_t) r * kMelBands);
            gaps += histGap[(size_t) src];
        }
        const long long f0 = framesTotal - kPatchFrames;
        const double step = fe.inputRate() / 16000.0;
        s.start = (long long) std::llround(160.0 * (double) f0 * step);
        s.end = (long long) std::llround((160.0 * (double) (framesTotal - 1) + 400.0) * step);
        s.gap = (float) gaps / (float) kPatchFrames;
        s.gen = generation.load();
        slotWrite.store(w + 1, std::memory_order_release);
    }
    if (offline && running.load()) {
        // offline render: every result is in before the audio goes on (same output on any computer)
        while (slotRead.load(std::memory_order_acquire) != slotWrite.load(std::memory_order_relaxed) && running.load())
            std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
}

bool SoundScene::pop(PatchResult& r) {
    const unsigned gen = generation.load();
    while (true) {
        const int rd = resRead.load(std::memory_order_relaxed);
        if (rd == resWrite.load(std::memory_order_acquire)) return false;
        const Result& res = results[rd % kResults];
        const bool current = res.gen == gen;
        if (current) r = res.r;
        resRead.store(rd + 1, std::memory_order_release);
        if (current) return true;
    }
}

void SoundScene::workerLoop() {
    while (running.load()) {
        const int rd = slotRead.load(std::memory_order_relaxed);
        if (rd == slotWrite.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        const Slot& s = slots[rd % kSlots];
        runner->run(s.patch.data(), scores.data());
        Result res;
        res.gen = s.gen;
        res.r.startSample = s.start;
        res.r.endSample = s.end;
        res.r.gapFraction = s.gap;
        categoryScores(scores.data(), res.r.category, res.r.voice);
        int top = 0;
        for (int k = 1; k < kYamnetClasses; ++k) if (scores[(size_t) k] > scores[(size_t) top]) top = k;
        res.r.topClass = top;
        res.r.topScore = scores[(size_t) top];
        const int w = resWrite.load(std::memory_order_relaxed);
        if (w - resRead.load(std::memory_order_acquire) < kResults) {
            results[w % kResults] = res;
            resWrite.store(w + 1, std::memory_order_release);
        }
        slotRead.store(rd + 1, std::memory_order_release);
    }
}

} // namespace dmd
