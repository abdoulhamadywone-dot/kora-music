// Diagnostic Musique Denoise — processing engine (see Engine.h)
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace dmd {

static constexpr double kPi = 3.14159265358979323846;
static constexpr float kDdAlpha = 0.97f;     // decision-directed smoothing (no "musical noise")
static constexpr float kBleedOver = 2.0f;    // residual bleed over-estimation

static inline float powToDb(double p) { return (float) (10.0 * std::log10(std::max(p, 1.0e-30))); }
static inline float toward(float v, float target, float step) {
    return v < target ? std::min(target, v + step) : std::max(target, v - step);
}
static inline float smoothstep01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// ------------------------------------------------------------------ setup
void Engine::prepare(double sampleRate, int numChannels) {
    numChannels = std::clamp(numChannels, 1, kMaxChannels);
    if (sampleRate == sr && numChannels == nch) { reset(); return; }
    sr = sampleRate;
    nch = numChannels;
    H = sr <= 50000.0 ? 256 : (sr <= 100000.0 ? 512 : 1024);
    N = 4 * H;
    K = N / 2 + 1;
    P = (int) std::ceil(0.085 * sr / H);         // bleed path: direct sound and early reflections
    preDelay = H;
    fps = sr / H;
    maxPre = lookFor(0) + preDelay;
    maxLatency = maxPre + N + 2 * H;
    configureLook(params.lookMode);
    powerScale = 4.0f / ((float) N * (float) N);

    fft.init(N);
    anaWin.assign((size_t) N, 0.0f);
    synWin.assign((size_t) N, 0.0f);
    for (int n = 0; n < N; ++n) {
        const double hann = 0.5 - 0.5 * std::cos(2.0 * kPi * n / N);
        anaWin[(size_t) n] = (float) std::sqrt(hann);
        synWin[(size_t) n] = (float) (std::sqrt(hann) * 0.5);   // 4 overlapping Hann windows sum to 2
    }
    for (int c = 0; c < kMaxChannels; ++c) {
        Chan& C = ch[c];
        C.pre.assign((size_t) maxPre, 0.0f);
        C.dry.assign((size_t) maxLatency, 0.0f);
        C.hum.prepare(sr);
        C.mic.assign((size_t) H, 0.0f);
        C.err.assign((size_t) H, 0.0f);
        C.echo.assign((size_t) H, 0.0f);
        C.full.assign((size_t) H, 0.0f);
        C.anaBuf.assign((size_t) N, 0.0f);
        C.inBuf.assign((size_t) N, 0.0f);
        C.echoBuf.assign((size_t) N, 0.0f);
        for (auto& s : C.spec) s.assign((size_t) K, cpx());
        C.outAcc.assign((size_t) N, 0.0f);
        C.outBlk.assign((size_t) H, 0.0f);
        aec[c].prepare(H, P, sr);
    }
    refBlk.assign((size_t) H, 0.0f);
    rawMono.assign((size_t) H, 0.0f);
    anaMono.assign((size_t) H, 0.0f);
    scDelay.assign((size_t) std::max(1, lookFor(0)), 0.0f);
    anaDelay.assign((size_t) std::max(1, lookFor(0)), 0.0f);
    frame.assign((size_t) N, 0.0f);
    tmp.assign((size_t) N, 0.0f);
    ybuf.assign((size_t) K, cpx());
    reference.prepare(H, P);
    noise.prepare(K, fps);
    noiseAna.prepare(K, fps);
    analyzer.prepare(sr, H);
    resAvg = (float) (1.0 - std::exp(-1.0 / (0.5 * fps)));
    for (auto* v : { &Pa, &Pw, &Rw, &resNum, &resDen, &prevClean, &zeta, &rumbleMask, &rumbleCur, &specIn, &specOut, &specNoise })
        v->assign((size_t) K, 0.0f);
    for (auto& g : gains) g.assign((size_t) K, 1.0f);
    profileBins.assign((size_t) K, 0.0f);
    amb.assign((size_t) K, 0.0f);
    revEst.assign((size_t) K, 0.0f);
    Itot.assign((size_t) K, 0.0f);
    revR = std::max(1, (int) std::lround(0.05 * fps));          // late reverberation: after 50 ms
    revSmooth.assign((size_t) K, 0.0f);
    revStore.assign((size_t) K, 0.0f);
    revRing.assign((size_t) (revR * K), 0.0f);
    decayL.assign((size_t) std::max(8.0, 2.4 * fps), 0.0f);
    scene.prepare(sr);
    rumbleHzCur = -1.0f;
    {
        std::lock_guard<std::mutex> lk(specLock);
        shownBins = K;
        shownBinHz = sr / N;
    }
    applyLearnedToBins();
    noise.reset();
    trackInit = false;
    leadActive = false;
    resLearnt = false;
    reset();
}

void Engine::reset() {
    for (int c = 0; c < kMaxChannels; ++c) {
        Chan& C = ch[c];
        for (auto* v : { &C.pre, &C.dry, &C.mic, &C.err, &C.echo, &C.inBuf, &C.echoBuf, &C.outAcc, &C.outBlk })
            std::fill(v->begin(), v->end(), 0.0f);
        for (auto& s : C.spec) std::fill(s.begin(), s.end(), cpx());
        C.prePos = C.dryPos = 0;
        C.hum.reset();
    }
    reference.clear();
    std::fill(refBlk.begin(), refBlk.end(), 0.0f);
    refEnergy = 0;
    pos = 0;
    cur = 0;
    std::fill(prevClean.begin(), prevClean.end(), 0.0f);
    std::fill(zeta.begin(), zeta.end(), 100.0f);
    for (auto& g : gains) std::fill(g.begin(), g.end(), 1.0f);
    for (float& l : levels) l = -150.0f;
    gateDb = 0.0f;
    holdLeft = 0;
    aecRunning = false;
    inCount = 0;
    std::fill(scDelay.begin(), scDelay.end(), 0.0f);
    std::fill(anaDelay.begin(), anaDelay.end(), 0.0f);
    scDelayPos = anaDelayPos = 0;
    scene.reset();
    patchCount = patchNext = 0;
    std::fill(std::begin(sceneRun), std::end(sceneRun), 0);
    std::fill(amb.begin(), amb.end(), 0.0f);
    ambLearnt = false;
    sinceLead = 0;
    std::fill(revSmooth.begin(), revSmooth.end(), 0.0f);
    std::fill(revStore.begin(), revStore.end(), 0.0f);
    std::fill(revRing.begin(), revRing.end(), 0.0f);
    revPos = 0;
    voicePres = 0.0f;
    decayPos = -1;
    prevLead = false;
}

void Engine::configureLook(int mode) {
    lookMode = mode == 0 ? 0 : 1;
    look = lookFor(lookMode);
    preLen = look + preDelay;
    latency = preLen + N + 2 * H;
}

// ------------------------------------------------------------------ what the recogniser heard
SceneReport Engine::getScene() const {
    std::lock_guard<std::mutex> lk(sceneLock);
    SceneReport r = sceneShared;
    r.model = scene.hasModel();
    return r;
}

void Engine::restoreScene(const SceneReport& s) {
    std::lock_guard<std::mutex> lk(sceneLock);
    scenePending = s;
    sceneShared = s;
    sceneRestore = true;
}

void Engine::publishScene() {
    std::unique_lock<std::mutex> lk(sceneLock, std::try_to_lock);
    if (! lk.owns_lock()) return;
    if (sceneRestore) {
        const float keepLive[kNumCategories] = {};
        sceneAcc = scenePending;
        std::copy(keepLive, keepLive + kNumCategories, sceneAcc.live);
        sceneSamples = (long long) (sceneAcc.seconds * sr);
        sceneRestore = false;
    }
    sceneAcc.seconds = (float) ((double) sceneSamples / sr);
    sceneShared = sceneAcc;
}

// The sound groups heard around position `pos` (input samples), from the recognised patches that
// cover it. intrude = 1: a removed group, loud, with no singing or speech anywhere near: it goes
// even if it is as loud as the singer. keep = a group the user keeps is there.
void Engine::sceneAt(long long pos, float& intrude, float& softIntrude, float& keep) {
    intrude = softIntrude = keep = 0.0f;
    static const int cough = categoryIndex("cough");
    const unsigned int mask = params.removeMask;
    // Two kinds of evidence, on the 0.12 s grid of 0.96 s patches:
    //  - the noise: any patch that holds the frame (8 of them) may hear it; where in the patch
    //    the network hears a sound is not precise, so the noise only has to be heard in a few;
    //  - the voice: the patches centred on the frame (within +-0.18 s, the 3 nearest) hold at
    //    least 0.48 s on both sides of it, so a frame of the voice always sits in patches that
    //    hear plenty of the voice, even at the very start or end of a phrase: any one of them
    //    that hears speech or singing protects the frame.
    const long long near = (long long) (0.18 * sr);
    float actMax[kNumCategories] = {};
    int keepCount[kNumCategories] = {};
    float voiceNear = 0.0f;
    int cover = 0, centred = 0, latest = -1, strong = 0, present = 0, heard = 0;
    for (int i = 0; i < patchCount; ++i) {
        const PatchResult& p = patches[i];
        if (latest < 0 || p.endSample > patches[latest].endSample) latest = i;
        if (pos < p.startSample || pos >= p.endSample) continue;
        ++cover;
        const long long centre = (p.startSample + p.endSample) / 2;
        if (centre >= pos - near && centre <= pos + near) {
            ++centred;
            voiceNear = std::max(voiceNear, p.voice);
        }
        const bool quiet = p.gapFraction >= 0.5f && p.voice < 0.5f;
        bool isStrong = false, isPresent = false, isHeard = false;
        for (int c = 0; c < kNumCategories; ++c) {
            const bool eligible = kCategories[c].where == Where::Anywhere || quiet;
            const float v = p.category[c], thr = kCategories[c].threshold;
            if (eligible) actMax[c] = std::max(actMax[c], v);
            if (! ((mask >> c) & 1u)) {
                if (eligible && v >= thr) ++keepCount[c];
                continue;
            }
            // a noise that is not a sound a singer can make
            const bool noise = kCategories[c].where == Where::Anywhere || c == cough;
            if (noise && v >= std::max(0.5f, thr)) isStrong = true;
            if (noise && v >= thr) isPresent = true;
            if (eligible && v >= thr) isHeard = true;
        }
        strong += isStrong ? 1 : 0;
        present += isPresent ? 1 : 0;
        heard += isHeard ? 1 : 0;
    }
    // display: what is heard at the output (in Direct mode, the last thing recognised)
    const PatchResult* shown = cover > 0 ? nullptr : (latest >= 0 ? &patches[latest] : nullptr);
    for (int c = 0; c < kNumCategories; ++c) {
        float v = actMax[c];
        if (shown != nullptr) {
            const bool quiet = shown->gapFraction >= 0.5f && shown->voice < 0.5f;
            v = (kCategories[c].where == Where::Anywhere || quiet) ? shown->category[c] : 0.0f;
        }
        sceneAcc.live[c] = v / kCategories[c].threshold;
    }
    if (cover == 0) return;
    // a sound the user keeps, heard in 2 patches or more
    for (int c = 0; c < kNumCategories; ++c)
        if (keepCount[c] >= 2) keep = 1.0f;
    if (lookMode != 0 || keep > 0.0f || centred == 0) return;     // decisions need the look-ahead
    // As loud as the singer: a removed noise heard in 3 patches (0.36 s of steps) or more,
    // clearly in one of them, and no speech or singing around the frame.
    if (strong >= 1 && present >= 3 && voiceNear < 0.15f) intrude = 1.0f;
    // Quieter than the singer (the gate checks the level): a removed sound heard in 3 patches
    // or more, little or no speech or singing around the frame.
    if (heard >= 3 && voiceNear < 0.3f) softIntrude = 1.0f;
}
// Room decay time and share of the echo, from the ends of the phrases. When the voice stops,
// the level drops at once to the echo (the step: how much of a held note was echo), then the
// echo dies away at the room's rate. A singer who lets a note die slowly only makes the decay
// slower and the step smaller, so the quickest decays are kept.
void Engine::trackDecay(float L, float T) {
    constexpr int kHist = (int) (sizeof(levelHist) / sizeof(levelHist[0]));
    levelHist[levelPos] = L;
    levelPos = (levelPos + 1) % kHist;
    auto past = [&](int i) { return levelHist[(levelPos - 1 - i + 2 * kHist) % kHist]; };   // i frames ago
    if (prevLead && ! leadActive && L > -110.0f) {
        // the held note: the loudest of the last 1.2 s; the decay starts where the level last
        // was within 3 dB of it
        const int back = std::min(kHist - 1, (int) std::lround(1.2 * fps));
        float mx = -200.0f;
        for (int i = 0; i <= back; ++i) mx = std::max(mx, past(i));
        int j = 0;
        while (j < back && past(j) < mx - 3.0f) ++j;
        decayStart = mx;
        decayPos = 0;
        for (int i = j; i >= 0 && decayPos < (int) decayL.size(); --i) decayL[(size_t) decayPos++] = past(i);
    } else if (decayPos >= 0) {
        if (leadActive || L > decayStart + 1.0f) { decayPos = -1; prevLead = leadActive; return; }   // sung again
        decayL[(size_t) decayPos++] = L;
        if (decayPos >= (int) decayL.size() || L < bgDb + 4.0f || L < decayStart - 40.0f) {
            // the slow part: from 6 dB under the note, over up to 25 dB, above the background
            const float top = decayStart - 6.0f;
            const float range = std::min(25.0f, top - (bgDb + 6.0f));
            if (range >= 10.0f) {
                double st = 0, sl = 0, stt = 0, stl = 0; int m = 0, first = -1, last = -1;
                for (int i = 0; i < decayPos; ++i) {
                    const float v = decayL[(size_t) i];
                    if (v > top || v < top - range) continue;
                    if (first < 0) first = i;
                    last = i;
                    const double t = i / fps;
                    st += t; sl += v; stt += t * t; stl += t * v; ++m;
                }
                if (m >= 4 && last > first) {
                    const double slope = (m * stl - st * sl) / std::max(1.0e-12, m * stt - st * st);   // dB/s
                    if (slope < -20.0) {
                        // the line through the slow part, back at the end of the note
                        const double at0 = (sl - slope * st) / m;
                        rt60s[rt60next] = (float) std::clamp(-60.0 / slope, 0.1, 3.0);
                        shares[rt60next] = (float) std::pow(10.0, std::clamp(at0 - decayStart, -30.0, 0.0) / 10.0);
                        rt60next = (rt60next + 1) % 32;
                        rt60n = std::min(rt60n + 1, 32);
                        if (rt60n >= 3) {
                            float v[32], s[32];
                            std::copy(rt60s, rt60s + rt60n, v);
                            std::copy(shares, shares + rt60n, s);
                            const int q = (int) (0.25f * (float) (rt60n - 1) + 0.5f);
                            std::nth_element(v, v + q, v + rt60n);
                            std::nth_element(s, s + q, s + rt60n);
                            rt60Live.store(v[q]);
                            shareLive.store(s[q]);
                        }
                    }
                }
            }
            decayPos = -1;
        }
    }
    (void) T;
    prevLead = leadActive;
}

// ------------------------------------------------------------------ learnt data
static float bandCentreHz(int b) { return 20.0f * std::pow(1000.0f, (float) b / (float) (kProfileBands - 1)); }

void Engine::applyLearnedToBins() {
    if (! learned.hasProfile || K == 0) { noise.setProfile(nullptr); return; }
    const double binHz = sr / N;
    for (int k = 0; k < K; ++k) {
        const double f = std::max(binHz * k, 20.0);
        const double u = std::clamp(std::log(f / 20.0) / std::log(1000.0) * (kProfileBands - 1), 0.0, (double) (kProfileBands - 1));
        const int b0 = std::min((int) u, kProfileBands - 2);
        const double t = u - b0;
        const double db = (1.0 - t) * learned.profileDb[b0] + t * learned.profileDb[b0 + 1];
        // density (mean square per Hz) -> |X(k)|^2
        profileBins[(size_t) k] = (float) (std::pow(10.0, db / 10.0) * N * sr / 4.0);
    }
    noise.setProfile(profileBins.data());
}

Learned Engine::getLearned() const {
    std::lock_guard<std::mutex> lk(sharedLock);
    return learnedShared;
}

void Engine::setLearned(const Learned& l) {
    std::lock_guard<std::mutex> lk(sharedLock);
    pendingLearned = l;
    learnedDirty = true;
    learnedShared = l;
}

void Engine::clearLearned() { setLearned(Learned()); }

Report Engine::getReport() const {
    std::lock_guard<std::mutex> lk(sharedLock);
    return reportShared;
}

void Engine::publish() {
    std::unique_lock<std::mutex> lk(sharedLock, std::try_to_lock);
    if (! lk.owns_lock()) { publishPending = true; return; }
    reportShared = report;
    if (learnedChanged) { learnedShared = learned; learnedChanged = false; }
    publishPending = false;
}

void Engine::pollControl() {
    {
        std::unique_lock<std::mutex> lk(sharedLock, std::try_to_lock);
        if (lk.owns_lock() && learnedDirty) {
            learned = pendingLearned;
            learnedDirty = false;
            lk.unlock();
            applyLearnedToBins();
        }
    }
    const int req = anaRequest.exchange(0);
    if (req == 1) {
        analyzer.begin();
        noiseAna = noise;                 // same sizes: no allocation
        noiseAna.setProfile(nullptr);     // the diagnostic must not be capped by an older profile
        for (int c = 0; c < kMaxChannels; ++c) std::fill(ch[c].anaBuf.begin(), ch[c].anaBuf.end(), 0.0f);
        anaFrames = 0;
        report = Report();
        sceneAcc = SceneReport();
        sceneSamples = 0;
        rt60n = 0;
        rt60Live.store(0.0f);
        shareLive.store(0.0f);
        anaRunning.store(true);
        publish();
    } else if (req == 2 && anaRunning.load()) {
        finishAnalysis();
    }
    if (publishPending) publish();
}

static void addSceneFindings(Report& r, float rt60) {
    r.rt60 = rt60;
    r.reverbFound = r.valid && rt60 >= 0.35f;
    r.ambUnderDb = r.leadDb - r.backgroundDb;
    r.ambUnderFound = r.valid && (r.musicInGaps || r.ambienceFound) && r.ambUnderDb < 40.0f;
}

void Engine::finishAnalysis() {
    anaRunning.store(false);
    analyzer.compute(report);
    addSceneFindings(report, rt60Live.load());
    if (report.valid) {
        learned.humHz = report.humFound ? report.humHz : 0.0f;
        learned.gateThresholdDb = report.gateThresholdDb;
        if (report.rt60 > 0.0f) { learned.rt60 = report.rt60; learned.reverbShare = shareLive.load(); }
        // steady noise profile, as a density per band (independent of the FFT size)
        const float* lam = noise.estimate();
        const double binHz = sr / N;
        for (int b = 0; b < kProfileBands; ++b) {
            const double fc = bandCentreHz(b);
            const double lo = fc / std::pow(1000.0, 0.5 / (kProfileBands - 1));
            const double hi = fc * std::pow(1000.0, 0.5 / (kProfileBands - 1));
            int k0 = (int) std::floor(lo / binHz), k1 = (int) std::ceil(hi / binHz);
            k0 = std::clamp(k0, 1, K - 1);
            k1 = std::clamp(k1, k0, K - 1);
            double s = 0;
            for (int k = k0; k <= k1; ++k) s += lam[k];
            s /= (k1 - k0 + 1);
            learned.profileDb[b] = powToDb(s * 4.0 / (N * sr));
        }
        learned.hasProfile = true;
        learnedChanged = true;
        applyLearnedToBins();
    }
    anaFinished.store(true);
    publish();
}

// ------------------------------------------------------------------ audio
void Engine::process(float* const* io, int numCh, const float* const* side, int numSide, int n) {
    if (nch == 0 || n <= 0) return;
    if ((params.lookMode == 0 ? 0 : 1) != lookMode) { configureLook(params.lookMode); reset(); }
    if (sceneClear.exchange(false)) { sceneAcc = SceneReport(); sceneSamples = 0; }
    pollControl();
    sideConnected = side != nullptr && numSide > 0;
    const int chs = std::min(numCh, nch);

    const double f0 = params.humMode == 1 ? 50.0 : params.humMode == 2 ? 60.0
                    : (learned.humHz > 0.0f ? (double) learned.humHz : 50.0);
    const float humTarget = params.humOn ? 1.0f : 0.0f;
    const float humStep = (float) (1.0 / (0.05 * sr));
    const bool humRun = humTarget > 0.0f || humDepth > 0.0f;
    if (humRun)
        for (int c = 0; c < nch; ++c) ch[c].hum.setFundamental(f0);
    else if (! humIdle) {
        for (int c = 0; c < nch; ++c) ch[c].hum.reset();
        humIdle = true;
    }
    if (humRun) humIdle = false;
    const float gTarget = std::pow(10.0f, params.outputDb / 20.0f);
    const float gCoef = (float) (1.0 - std::exp(-1.0 / (0.02 * sr)));
    const float lrTarget = params.listenRemoved ? 1.0f : 0.0f;
    const float lrStep = (float) (1.0 / (0.02 * sr));
    const bool ana = anaRunning.load();

    int done = 0;
    while (done < n) {
        const int todo = std::min(n - done, H - pos);
        for (int i = 0; i < todo; ++i) {
            float s = 0.0f;
            for (int c = 0; c < chs; ++c) s += io[c][done + i];
            s /= (float) std::max(1, chs);
            rawMono[(size_t) i] = std::fabs(s) <= 1.0e3f ? s : 0.0f;
        }
        if (ana) {
            // the diagnostic relates the raw input to the processed frames: same delay
            if (look > 0) {
                for (int i = 0; i < todo; ++i) {
                    anaMono[(size_t) i] = anaDelay[(size_t) anaDelayPos];
                    anaDelay[(size_t) anaDelayPos] = rawMono[(size_t) i];
                    if (++anaDelayPos >= look) anaDelayPos = 0;
                }
                analyzer.raw(anaMono.data(), todo);
            } else {
                analyzer.raw(rawMono.data(), todo);
            }
        }
        // the recogniser hears the input before the look-ahead delay. In Direct mode it only lists
        // the sounds (no decision waits for it): one patch every 0.48 s instead of 0.12 s, a quarter
        // of the work.
        sceneStride = lookMode == 0 ? 1 : 4;
        scene.setHopFrames(kPatchHop * sceneStride);
        scene.push(rawMono.data(), todo, sceneT, params.offline);
        inCount += todo;
        sceneSamples += todo;
        {
            PatchResult r;
            while (scene.pop(r)) {
                patches[patchNext] = r;
                patchNext = (patchNext + 1) % kPatchHist;
                patchCount = std::min(patchCount + 1, kPatchHist);
                const bool quiet = r.gapFraction >= 0.5f && r.voice < 0.5f;
                for (int c = 0; c < kNumCategories; ++c) {
                    // listed once heard in 2 of 3 patches in a row: one patch alone is often a
                    // mistake (human sounds: in the gaps, or with no singer heard at all)
                    const bool eligible = kCategories[c].where == Where::Anywhere || quiet || r.voice < 0.2f;
                    const bool on = eligible && r.category[c] >= kCategories[c].threshold;
                    sceneRun[c] = ((sceneRun[c] << 1) | (on ? 1 : 0)) & 7;
                    if (! on || (sceneRun[c] == 1 || sceneRun[c] == 4 || sceneRun[c] == 0)) continue;
                    sceneAcc.count[c] += sceneStride;
                    sceneAcc.best[c] = std::max(sceneAcc.best[c], r.category[c]);
                    sceneAcc.lastSeconds[c] = (float) ((double) sceneSamples / sr);
                }
            }
        }
        if (sideConnected) {
            const float inv = 1.0f / (float) numSide;
            for (int i = 0; i < todo; ++i) {
                float r = 0.0f;
                for (int s = 0; s < numSide; ++s) r += side[s][done + i];
                r *= inv;
                if (! (std::fabs(r) <= 1.0e3f)) r = 0.0f;   // NaN / inf / absurd values
                if (look > 0) {                              // held back like the voice
                    const float d = scDelay[(size_t) scDelayPos];
                    scDelay[(size_t) scDelayPos] = r;
                    if (++scDelayPos >= look) scDelayPos = 0;
                    r = d;
                }
                refBlk[(size_t) (pos + i)] = r;
                refEnergy += (double) r * r;
            }
        } else {
            std::fill(refBlk.begin() + pos, refBlk.begin() + pos + todo, 0.0f);
        }

        float hd = humDepth, og = outGain, lr = listenMix;
        for (int c = 0; c < nch; ++c) {
            Chan& C = ch[c];
            float* x = c < chs ? io[c] + done : nullptr;
            hd = humDepth; og = outGain; lr = listenMix;
            for (int i = 0; i < todo; ++i) {
                float in = x != nullptr ? x[i] : 0.0f;
                if (! (std::fabs(in) <= 1.0e3f)) in = 0.0f;   // NaN / inf / absurd values
                const float dryv = C.dry[(size_t) C.dryPos];
                C.dry[(size_t) C.dryPos] = in;
                if (++C.dryPos >= latency) C.dryPos = 0;
                float d = C.pre[(size_t) C.prePos];
                C.pre[(size_t) C.prePos] = in;
                if (++C.prePos >= preLen) C.prePos = 0;
                if (humRun) {
                    hd = toward(hd, humTarget, humStep);
                    d = C.hum.process(d, hd);
                }
                C.mic[(size_t) (pos + i)] = d;
                og += gCoef * (gTarget - og);
                lr = toward(lr, lrTarget, lrStep);
                const float wet = C.outBlk[(size_t) (pos + i)];
                const float y = wet + lr * (dryv - 2.0f * wet);   // lr = 1: input - output
                if (x != nullptr) x[i] = y * og;
            }
        }
        humDepth = hd; outGain = og; listenMix = lr;
        pos += todo;
        done += todo;
        if (pos == H) {
            processHop();
            pos = 0;
        }
    }
    for (int c = nch; c < numCh; ++c) std::memset(io[c], 0, sizeof(float) * (size_t) n);
}

void Engine::processHop() {
    ++hops;
    const int slot = cur;
    const bool ana = anaRunning.load();

    // ---- side-chain: instrumental present (above -80 dBFS) within the last 2 s
    const double refMs = refEnergy / H;
    refEnergy = 0;
    if (sideConnected && refMs > 1.0e-8) scHold = (int) (2.0 * fps);
    else if (scHold > 0) --scHold;
    const bool sc = scHold > 0;
    scActive.store(sc);

    // ---- headphone bleed canceller
    const bool runAec = sc && (params.bleedOn || ana);
    if (runAec && ! aecRunning) { reference.clear(); nearHold = 0; }
    aecRunning = runAec;
    const float aTarget = (sc && params.bleedOn) ? 1.0f : 0.0f;
    const float a0 = bleedAmt, a1 = toward(bleedAmt, aTarget, 1.0f / 16.0f);
    bleedAmt = a1;
    double micE = 0, errE = 0, echoE = 0;
    if (runAec) {
        // the canceller learns only in the silences (with a hold over the end of the phrases);
        // it also detects attacks itself, in the same block
        if (aecLead) nearHold = (int) std::lround(0.2 * fps);
        else if (nearHold > 0) --nearHold;
        const bool nearEnd = aecLead || nearHold > 0;
        reference.push(refBlk.data());
        for (int c = 0; c < nch; ++c) {
            Chan& C = ch[c];
            aec[c].process(reference, C.mic.data(), C.err.data(), C.echo.data(), nearEnd);
            micE += aec[c].micEnergy;
            errE += aec[c].errEnergy;
            echoE += aec[c].echoEnergy;
        }
    }
    for (int c = 0; c < nch; ++c) {
        Chan& C = ch[c];
        if (ana) std::copy(runAec ? C.err.begin() : C.mic.begin(), runAec ? C.err.end() : C.mic.end(), C.full.begin());
        if (runAec && (a0 > 0.0f || a1 > 0.0f)) {
            for (int i = 0; i < H; ++i) {
                const float a = a0 + (a1 - a0) * (float) (i + 1) / (float) H;
                const float est = C.mic[(size_t) i] - C.err[(size_t) i];
                C.echo[(size_t) i] = a * est;
                C.err[(size_t) i] = C.mic[(size_t) i] - a * est;
            }
        } else {
            std::copy(C.mic.begin(), C.mic.end(), C.err.begin());
            std::fill(C.echo.begin(), C.echo.end(), 0.0f);
        }
    }

    // ---- STFT of the (bleed-cancelled) vocal and of the bleed estimate
    const bool residual = runAec;
    std::fill(Pw.begin(), Pw.end(), 0.0f);
    std::fill(Rw.begin(), Rw.end(), 0.0f);
    const float invCh = 1.0f / (float) nch;
    for (int c = 0; c < nch; ++c) {
        Chan& C = ch[c];
        std::memmove(C.inBuf.data(), C.inBuf.data() + H, sizeof(float) * (size_t) (N - H));
        std::copy(C.err.begin(), C.err.end(), C.inBuf.begin() + (N - H));
        for (int n = 0; n < N; ++n) frame[(size_t) n] = C.inBuf[(size_t) n] * anaWin[(size_t) n];
        cpx* S = C.spec[slot].data();
        fft.forward(frame.data(), S);
        for (int k = 0; k < K; ++k) Pw[(size_t) k] += norm2(S[k]) * invCh;

        std::memmove(C.echoBuf.data(), C.echoBuf.data() + H, sizeof(float) * (size_t) (N - H));
        std::copy(C.echo.begin(), C.echo.end(), C.echoBuf.begin() + (N - H));
        if (residual) {
            for (int n = 0; n < N; ++n) frame[(size_t) n] = C.echoBuf[(size_t) n] * anaWin[(size_t) n];
            fft.forward(frame.data(), ybuf.data());
            for (int k = 0; k < K; ++k) Rw[(size_t) k] += norm2(ybuf[(size_t) k]) * invCh;
        }
    }
    // The diagnostic always hears the vocal with the bleed fully cancelled (when the
    // instrumental is connected), even while the bleed removal is off: the air, the ambience
    // and the rest are measured for what they are, not mixed up with the music.
    const bool split = ana && runAec && (a0 < 1.0f || a1 < 1.0f);
    if (ana) {
        if (split) std::fill(Pa.begin(), Pa.end(), 0.0f);
        for (int c = 0; c < nch; ++c) {
            Chan& C = ch[c];
            std::memmove(C.anaBuf.data(), C.anaBuf.data() + H, sizeof(float) * (size_t) (N - H));
            std::copy(C.full.begin(), C.full.end(), C.anaBuf.begin() + (N - H));
            if (! split) continue;
            for (int n = 0; n < N; ++n) frame[(size_t) n] = C.anaBuf[(size_t) n] * anaWin[(size_t) n];
            fft.forward(frame.data(), ybuf.data());
            for (int k = 0; k < K; ++k) Pa[(size_t) k] += norm2(ybuf[(size_t) k]) * invCh;
        }
    }
    const float* PA = split ? Pa.data() : Pw.data();

    // ---- lead / background boundary
    const double binHz = sr / N;
    const int kLo = std::max(1, (int) std::lround(120.0 / binHz));
    const int kHi = std::min(K - 1, (int) std::lround(8000.0 / binHz));
    double band = 0;
    for (int k = kLo; k <= kHi; ++k) band += Pw[(size_t) k];
    const float L = powToDb(band * powerScale);
    if (L > -110.0f) {                   // digital silence (pre-roll) teaches nothing
        if (! trackInit) { bgDb = leadDb = L; trackInit = true; }
        if (L < bgDb) bgDb += 0.5f * (L - bgDb);
        else bgDb += std::min(L - bgDb, (float) (3.0 / fps));
        if (L > leadDb) leadDb += 0.3f * (L - leadDb);
        else leadDb = std::max(bgDb, leadDb - (float) (2.0 / fps));
    }
    const bool learntT = learned.gateThresholdDb > -199.0f;
    float T = learntT ? learned.gateThresholdDb
                      : bgDb + 0.45f * std::max(leadDb - bgDb, 12.0f);
    T += params.gateThresholdOffsetDb;
    leadActive = L > T;
    // the bleed canceller wants a stricter boundary: before it has converged, loud bleed (a kick)
    // must not be taken for the singer, or it never learns the loud parts of the song
    aecLead = L > (learntT ? T : bgDb + 0.6f * std::max(leadDb - bgDb, 12.0f) + params.gateThresholdOffsetDb);
    // without an analysis the gate only acts once a clear lead/background contrast is known
    const bool gateAllowed = learntT || (leadDb - bgDb >= 15.0f && hops > (long long) (2.0 * fps));
    sceneT = T;
    trackDecay(L, T);
    if (leadActive) sinceLead = 0; else ++sinceLead;

    // ---- steady noise
    double full = 0;
    for (int k = 1; k < K; ++k) full += Pw[(size_t) k];
    noise.update(Pw.data(), full * powerScale < 1.0e-12);   // below -120 dBFS: digital silence
    const float* lam = noise.estimate();

    // ---- background between the phrases (well after the end of a phrase: not its echo)
    if (! leadActive && L < T - 3.0f && L > -110.0f && sinceLead > (int) (0.3 * fps)) {
        if (! ambLearnt) { std::copy(Pw.begin(), Pw.end(), amb.begin()); ambLearnt = true; }
        else {
            const float a = (float) (1.0 / (0.75 * fps));
            // a sudden loud event counts for little (clipped at 4x the average, or at 4x the
            // steady noise when the average is still lower: it starts from a single frame)
            for (int k = 0; k < K; ++k) {
                const float ref = std::max(amb[(size_t) k], lam[k]);
                amb[(size_t) k] += a * (std::min(Pw[(size_t) k], 4.0f * ref + 1.0e-20f) - amb[(size_t) k]);
            }
        }
    } else if (ambLearnt) {
        const float a = (float) (1.0 / (12.0 * fps));      // long phrases: slowly back to the steady noise
        for (int k = 0; k < K; ++k) amb[(size_t) k] += a * (lam[k] - amb[(size_t) k]);
    }

    // ---- room echo: late reverberation, after 50 ms (Lebart et al. 2001, with the share of the
    // echo in the sound as in Habets 2009). The echo of each bin is followed as a store of energy
    // that the voice fills and that empties at the room's rate; what is still in it 50 ms later
    // is the late echo. A close voice fills it little: a held note is barely touched, while the
    // tail after the phrase, which is nothing but echo, is lowered.
    const bool measured = learned.rt60 > 0.0f || rt60Live.load() > 0.0f;
    const float rt = learned.rt60 > 0.0f ? learned.rt60 : (rt60Live.load() > 0.0f ? rt60Live.load() : 0.4f);
    float share = learned.rt60 > 0.0f ? learned.reverbShare : shareLive.load();
    if (! measured || share <= 0.0f) share = 0.2f;
    share = std::clamp(share, 0.01f, 0.95f);
    const float delta = (float) (3.0 * std::log(10.0) / std::clamp(rt, 0.1f, 2.0f));
    const float cR = std::exp(-2.0f * delta * (float) revR / (float) fps);
    const float aR = std::exp(-2.0f * delta / (float) fps);                  // one hop of decay
    const float fill = share * (1.0f - aR) / (1.0f - share * aR);            // held note: store = share x power
    float* revOld = &revRing[(size_t) revPos * (size_t) K];
    for (int k = 0; k < K; ++k) {
        float& st = revSmooth[(size_t) k];
        const float S = 0.5f * (revStore[(size_t) k] + Pw[(size_t) k]);
        revStore[(size_t) k] = Pw[(size_t) k];
        st = aR * st + fill * std::max(S - aR * st, 0.0f);
        const float past = revOld[k];
        revOld[k] = st;
        revEst[(size_t) k] = cR * past;
    }
    revPos = (revPos + 1) % revR;

    // ---- diagnostic
    if (ana) {
        double fullA = 0;
        for (int k = 1; k < K; ++k) fullA += PA[k];
        noiseAna.update(PA, fullA * powerScale < 1.0e-12);
        const float* lamA = noiseAna.estimate();
        double bandA = 0;
        for (int k = kLo; k <= kHi; ++k) bandA += PA[k];
        FrameInfo f;
        f.levelDb = powToDb(bandA * powerScale);
        double nb = 0, nf = 0, low = 0, lowMid = 0, hfb = 0, mid = 0;
        const int k60 = std::max(1, (int) std::floor(60.0 / binHz));
        for (int k = 1; k < K; ++k) {
            const double fk = k * binHz;
            if (k >= kLo && k <= kHi) nb += lamA[k];
            if (fk >= 60.0) nf += lamA[k];
            if (k <= k60 && fk < 60.0) low += PA[k];
            else if (fk < 250.0) lowMid += PA[k];
            if (fk >= 5000.0 && fk < 12000.0) hfb += PA[k];
            if (fk >= 300.0 && fk < 3000.0) mid += PA[k];
        }
        f.noiseBandDb = powToDb(nb * powerScale);
        f.noiseFullDb = powToDb(nf * powerScale);
        f.lowDb = powToDb(low * powerScale);
        f.lowMidDb = powToDb(lowMid * powerScale);
        {
            const int a = std::max(1, (int) std::lround(200.0 / binHz)), b = std::min(K - 1, (int) std::lround(5000.0 / binHz));
            double lg = 0, am = 0;
            for (int k = a; k <= b; ++k) { const double v = (double) PA[k] + 1.0e-20; lg += std::log(v); am += v; }
            const int m = b - a + 1;
            f.flatnessDb = (float) (10.0 / std::log(10.0) * (lg / m - std::log(am / m)));
        }
        f.hfDb = powToDb(hfb * powerScale);
        f.midDb = powToDb(mid * powerScale);
        f.sidechain = runAec;
        f.noiseValid = noiseAna.settled();
        f.micE = micE; f.errE = errE; f.echoE = echoE;
        f.samples = H * nch;
        analyzer.frame(f);
        ++anaFrames;
        if (anaFrames % (long long) std::max(1.0, fps / 2.0) == 0) {
            analyzer.compute(report);
            addSceneFindings(report, rt60Live.load());
            publish();
        }
        if (anaFrames > (long long) (180.0 * fps) || analyzer.full()) finishAnalysis();
    }

    // ---- reduction gains for this frame (decision-directed Wiener with a floor)
    const float step = (float) (1.0 / (0.1 * fps));
    wNoise = toward(wNoise, params.noiseOn ? 1.0f : 0.0f, step);
    wBleed = toward(wBleed, (params.bleedOn && runAec) ? 1.0f : 0.0f, step);
    wRumble = toward(wRumble, params.rumbleOn ? 1.0f : 0.0f, step);
    wGate = toward(wGate, params.gateOn ? 1.0f : 0.0f, step);
    wAmb = toward(wAmb, (params.ambOn && ambLearnt) ? 1.0f : 0.0f, step);
    wRev = toward(wRev, params.reverbOn ? 1.0f : 0.0f, step);
    float* G = gains[slot].data();
    // 1.2: while the singer sings, the noise is masked by the voice: the reductions go only part of
    // the way (the voice keeps its presence and air, nothing sounds muffled); between the phrases
    // they go the whole way. Fast to protect the start of a phrase, slow to let go after it.
    {
        const float target = leadActive ? smoothstep01((L - T) / 6.0f) : 0.0f;
        voicePres = target > voicePres ? target : voicePres + (target - voicePres) * (float) (1.0 / (0.2 * fps));
    }
    const float keepN = 1.0f - kVoiceKeepNoise * voicePres, keepR = 1.0f - kVoiceKeepEcho * voicePres;
    const float gN = std::pow(10.0f, -params.noiseDb * keepN / 20.0f);
    const float gB = std::pow(10.0f, -params.bleedDb / 20.0f);
    const float gA = std::pow(10.0f, -params.ambDb * keepN / 20.0f);
    const float gR = std::pow(10.0f, -params.reverbDb * keepR / 20.0f);
    // what the canceller leaves of the bleed, per bin: learnt in the silences, as a share of
    // the bleed it estimates
    bool learnt = false;
    for (int c = 0; c < nch; ++c) learnt = learnt || aec[c].learning();
    if (runAec && learnt && a0 >= 1.0f) {
        const float b = resAvg;
        for (int k = 0; k < K; ++k) {
            resNum[(size_t) k] += b * (Pw[(size_t) k] - resNum[(size_t) k]);
            resDen[(size_t) k] += b * (Rw[(size_t) k] - resDen[(size_t) k]);
        }
        resLearnt = true;
    }
    const float bleedW = runAec ? wBleed * kBleedOver : 0.0f;
    if (bleedW > 0.0f)
        for (int k = 0; k < K; ++k)
            Rw[(size_t) k] *= resLearnt ? std::clamp(resNum[(size_t) k] / (resDen[(size_t) k] + 1.0e-30f), 0.002f, 1.0f) : 1.0f;
    if (wNoise <= 0.0f && bleedW <= 0.0f && wAmb <= 0.0f && wRev <= 0.0f) {
        for (int k = 0; k < K; ++k) { G[k] = 1.0f; prevClean[(size_t) k] = Pw[(size_t) k]; zeta[(size_t) k] = 100.0f; }
    } else {
        // everything that is not the singer, per bin, and the floor each part may be lowered to
        for (int k = 0; k < K; ++k) {
            const float lamN = wNoise * lam[k];
            const float lamB = bleedW * Rw[(size_t) k];
            // the background learnt between the phrases, beyond the steady noise already counted
            const float lamA = wAmb * std::max(amb[(size_t) k] - wNoise * lam[k], 0.0f);
            const float lamR = wRev * revEst[(size_t) k];
            const float I = lamN + lamB + lamA + lamR;
            Itot[(size_t) k] = I;
            tmp[(size_t) k] = I > 1.0e-30f ? (lamN * gN + lamB * gB + lamA * gA + lamR * gR) / I : 1.0f;
        }
        for (int k = 0; k < K; ++k) {
            const float I = Itot[(size_t) k];
            const float Pk = Pw[(size_t) k];
            if (I < 1.0e-30f) { G[k] = 1.0f; prevClean[(size_t) k] = Pk; zeta[(size_t) k] = 100.0f; continue; }
            const float gamma = Pk / I;
            float xi = kDdAlpha * prevClean[(size_t) k] / I + (1.0f - kDdAlpha) * std::max(gamma - 1.0f, 0.0f);
            xi = std::max(xi, 1.0e-3f);
            float g = xi / (1.0f + xi);
            const float fl = tmp[(size_t) k];
            g = std::max(g, fl);
            prevClean[(size_t) k] = g * g * Pk;
            // Presence of wanted sound in this bin, from the SNR smoothed over 3 bins and a few
            // frames. Where nothing but noise is present the gain sits exactly on the floor: the
            // noise keeps its natural texture, only quieter (no "musical noise" twinkles from
            // single bins that randomly stick out).
            const int kl = std::max(0, k - 1), kr = std::min(K - 1, k + 1);
            const float gl = Pw[(size_t) kl] / std::max(Itot[(size_t) kl], 1.0e-30f);
            const float gr = Pw[(size_t) kr] / std::max(Itot[(size_t) kr], 1.0e-30f);
            float& z = zeta[(size_t) k];
            z = 0.6f * z + 0.4f * std::min((gl + 2.0f * gamma + gr) * 0.25f, 1.0e4f);
            const float pres = smoothstep01((z - 2.0f) / 3.0f);
            G[k] = fl + pres * (g - fl);
        }
        // DC bin: real-valued, its statistics fool the noise tracker; it follows its neighbour
        G[0] = G[1];
    }

    // ---- rumble high-pass (zero phase)
    if (params.rumbleHz != rumbleHzCur) updateRumbleMask();
    if (wRumble > 0.0f)
        for (int k = 0; k < K; ++k) rumbleCur[(size_t) k] = 1.0f - wRumble * (1.0f - rumbleMask[(size_t) k]);

    // ---- ambience gate, decided with 2 frames of look-ahead
    levels[slot] = L;
    const int d = (slot + 1) % 3;    // the frame that leaves now (2 hops old)
    const float Lmax = std::max(levels[0], std::max(levels[1], levels[2]));
    float target = 0.0f;
    if (gateAllowed && params.gateOn) {
        const float below = T - Lmax;
        target = below <= 0.0f ? 0.0f : -params.gateDb * smoothstep01(below / 6.0f);
    }
    // what was recognised around the frame that leaves now
    bool recognised = false;
    {
        const long long centre = inCount - preLen - N / 2 - 2 * H;
        float intrude = 0.0f, soft = 0.0f, keep = 0.0f;
        sceneAt(centre, intrude, soft, keep);
        // the singer's own level: what is well below it and recognised as something else is not
        // the voice nearest the microphone
        const float softDist = std::clamp(10.0f - params.gateThresholdOffsetDb, 3.0f, 30.0f);
        if (params.gateOn && (intrude > 0.0f || (soft > 0.0f && Lmax < leadDb - softDist))) {
            target = -params.gateDb;                                                   // a goat between two phrases
            recognised = true;
        }
        if (keep > 0.0f) target = std::max(target, -std::min(params.gateDb, 6.0f));    // a sound the user keeps
    }
    if (target >= gateDb) {
        gateDb = target;
        if (target > -0.5f) holdLeft = (int) (0.15 * fps);
    } else if (holdLeft > 0) {
        --holdLeft;
    } else {
        // a recognised noise is shut quickly (it starts loud and covers the change); the gentle
        // 0.25 s fade is for the quiet sounds between the phrases
        const double fade = recognised ? 0.04 : 0.25;
        gateDb = std::max(target, gateDb - (float) (std::max(params.gateDb, 1.0f) / (fade * fps)));
    }
    const float gGate = 1.0f + wGate * (std::pow(10.0f, gateDb / 20.0f) - 1.0f);
    gateMeter.store(20.0f * std::log10(std::max(gGate, 1.0e-6f)));

    // ---- resynthesis of the delayed frame
    const float* Gd = gains[d].data();
    for (int c = 0; c < nch; ++c) {
        Chan& C = ch[c];
        const cpx* S = C.spec[d].data();
        if (wRumble > 0.0f)
            for (int k = 0; k < K; ++k) ybuf[(size_t) k] = S[k] * (Gd[k] * rumbleCur[(size_t) k] * gGate);
        else
            for (int k = 0; k < K; ++k) ybuf[(size_t) k] = S[k] * (Gd[k] * gGate);
        fft.inverse(ybuf.data(), tmp.data());
        for (int n = 0; n < N; ++n) C.outAcc[(size_t) n] += tmp[(size_t) n] * synWin[(size_t) n];
        std::copy(C.outAcc.begin(), C.outAcc.begin() + H, C.outBlk.begin());
        std::memmove(C.outAcc.data(), C.outAcc.data() + H, sizeof(float) * (size_t) (N - H));
        std::fill(C.outAcc.begin() + (N - H), C.outAcc.end(), 0.0f);
    }

    // ---- display (smoothed power per bin)
    {
        std::unique_lock<std::mutex> lk(specLock, std::try_to_lock);
        if (lk.owns_lock()) {
            const float s = 0.7f;
            for (int k = 0; k < K; ++k) {
                const float r = wRumble > 0.0f ? rumbleCur[(size_t) k] : 1.0f;
                const float gt = G[k] * r * gGate;
                specIn[(size_t) k] = s * specIn[(size_t) k] + (1.0f - s) * Pw[(size_t) k] * powerScale;
                specOut[(size_t) k] = s * specOut[(size_t) k] + (1.0f - s) * Pw[(size_t) k] * gt * gt * powerScale;
                specNoise[(size_t) k] = s * specNoise[(size_t) k] + (1.0f - s) * lam[k] * powerScale;
            }
            ++specVersion;
        }
    }
    if (hops % (long long) std::max(1.0, fps / 8.0) == 0) publishScene();
    cur = (cur + 1) % 3;
}

void Engine::updateRumbleMask() {
    rumbleHzCur = params.rumbleHz;
    const double binHz = sr / N, fc = std::max(20.0f, rumbleHzCur);
    for (int k = 0; k < K; ++k) {
        const double f = k * binHz;
        // 6th-order Butterworth high-pass magnitude, applied with zero phase (no phase shift on
        // the voice; steep, since an STFT bin at this resolution is ~40 Hz wide)
        rumbleMask[(size_t) k] = k == 0 ? 0.0f : (float) (1.0 / std::sqrt(1.0 + std::pow(fc / f, 12.0)));
    }
}

bool Engine::getSpectrum(SpectrumView& v) const {
    std::lock_guard<std::mutex> lk(specLock);
    if (shownBins == 0) return false;
    v.bins = shownBins;
    v.binHz = shownBinHz;
    v.input.resize((size_t) shownBins);
    v.output.resize((size_t) shownBins);
    v.noise.resize((size_t) shownBins);
    for (int k = 0; k < shownBins; ++k) {
        v.input[(size_t) k] = powToDb(specIn[(size_t) k]);
        v.output[(size_t) k] = powToDb(specOut[(size_t) k]);
        v.noise[(size_t) k] = powToDb(specNoise[(size_t) k]);
    }
    return true;
}

} // namespace dmd
