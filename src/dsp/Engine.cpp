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
    latency = preDelay + N + 2 * H;
    fps = sr / H;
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
        C.pre.assign((size_t) preDelay, 0.0f);
        C.dry.assign((size_t) latency, 0.0f);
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
        anaRunning.store(true);
        publish();
    } else if (req == 2 && anaRunning.load()) {
        finishAnalysis();
    }
    if (publishPending) publish();
}

void Engine::finishAnalysis() {
    anaRunning.store(false);
    analyzer.compute(report);
    if (report.valid) {
        learned.humHz = report.humFound ? report.humHz : 0.0f;
        learned.gateThresholdDb = report.gateThresholdDb;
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
        if (ana) {
            for (int i = 0; i < todo; ++i) {
                float s = 0.0f;
                for (int c = 0; c < chs; ++c) s += io[c][done + i];
                s /= (float) std::max(1, chs);
                rawMono[(size_t) i] = std::fabs(s) <= 1.0e3f ? s : 0.0f;
            }
            analyzer.raw(rawMono.data(), todo);
        }
        if (sideConnected) {
            const float inv = 1.0f / (float) numSide;
            for (int i = 0; i < todo; ++i) {
                float r = 0.0f;
                for (int s = 0; s < numSide; ++s) r += side[s][done + i];
                r *= inv;
                if (! (std::fabs(r) <= 1.0e3f)) r = 0.0f;   // NaN / inf / absurd values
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
                if (++C.dryPos == latency) C.dryPos = 0;
                float d = C.pre[(size_t) C.prePos];
                C.pre[(size_t) C.prePos] = in;
                if (++C.prePos == preDelay) C.prePos = 0;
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

    // ---- steady noise
    double full = 0;
    for (int k = 1; k < K; ++k) full += Pw[(size_t) k];
    noise.update(Pw.data(), full * powerScale < 1.0e-12);   // below -120 dBFS: digital silence
    const float* lam = noise.estimate();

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
            publish();
        }
        if (anaFrames > (long long) (180.0 * fps) || analyzer.full()) finishAnalysis();
    }

    // ---- reduction gains for this frame (decision-directed Wiener with a floor)
    const float step = (float) (1.0 / (0.1 * fps));
    wNoise = toward(wNoise, params.noiseOn ? 1.0f : 0.0f, step);
    wBleed = toward(wBleed, (params.bleedOn && runAec) ? 1.0f : 0.0f, step);
    wRumble = toward(wRumble, params.rumbleOn ? 1.0f : 0.0f, step);
    wGate = toward(wGate, (params.gateOn && gateAllowed) ? 1.0f : 0.0f, step);
    float* G = gains[slot].data();
    const float gN = std::pow(10.0f, -params.noiseDb / 20.0f);
    const float gB = std::pow(10.0f, -params.bleedDb / 20.0f);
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
    if (wNoise <= 0.0f && bleedW <= 0.0f) {
        for (int k = 0; k < K; ++k) { G[k] = 1.0f; prevClean[(size_t) k] = Pw[(size_t) k]; zeta[(size_t) k] = 100.0f; }
    } else {
        for (int k = 0; k < K; ++k) {
            const float lamN = wNoise * lam[k];
            const float lamB = bleedW * Rw[(size_t) k];
            const float I = lamN + lamB;
            const float Pk = Pw[(size_t) k];
            if (I < 1.0e-30f) { G[k] = 1.0f; prevClean[(size_t) k] = Pk; zeta[(size_t) k] = 100.0f; continue; }
            const float gamma = Pk / I;
            float xi = kDdAlpha * prevClean[(size_t) k] / I + (1.0f - kDdAlpha) * std::max(gamma - 1.0f, 0.0f);
            xi = std::max(xi, 1.0e-3f);
            float g = xi / (1.0f + xi);
            const float fl = (lamN * gN + lamB * gB) / I;
            g = std::max(g, fl);
            prevClean[(size_t) k] = g * g * Pk;
            // Presence of wanted sound in this bin, from the SNR smoothed over 3 bins and a few
            // frames. Where nothing but noise is present the gain sits exactly on the floor: the
            // noise keeps its natural texture, only quieter (no "musical noise" twinkles from
            // single bins that randomly stick out).
            const float gl = Pw[(size_t) std::max(0, k - 1)] / std::max(lamN + bleedW * Rw[(size_t) std::max(0, k - 1)], 1.0e-30f);
            const float gr = Pw[(size_t) std::min(K - 1, k + 1)] / std::max(lamN + bleedW * Rw[(size_t) std::min(K - 1, k + 1)], 1.0e-30f);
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
    if (target >= gateDb) {
        gateDb = target;
        if (target > -0.5f) holdLeft = (int) (0.15 * fps);
    } else if (holdLeft > 0) {
        --holdLeft;
    } else {
        gateDb = std::max(target, gateDb - (float) (std::max(params.gateDb, 1.0f) / (0.25 * fps)));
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
