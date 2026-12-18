// Koddé e Kossam — voice bender engine
#include "Engine.h"
#include <cmath>

namespace kossam {

using namespace koravox;

void Engine::prepare(double sampleRate, int maxBlockSize) {
    sr = sampleRate;
    (void) maxBlockSize;
    const float fsr = (float) sr;
    detector.prepare(sr);
    marks.prepare(sr, detector.maxLagSamples());
    const float tMax = marks.maxPeriod();
    // output time = input time - latency (a grain for output t comes from a mark up to ~2 periods
    // later, analysed once `lookahead` more input has arrived)
    latency = marks.lookahead() + (int) std::ceil(2.0f * tMax) + 2;
    // the talkbox analyses the voice around the output chunk (half a window ahead): covered
    latency = std::max(latency, Talkbox::kWin / 2 + 64 + 8);
    ring.prepare(latency + 64 + (int) std::ceil(4.0f * tMax) + Talkbox::kWin + 256);
    lead.prepare((int) std::ceil(4.0f * tMax) + 512);
    for (auto& v : singerVoice) v.prepare((int) std::ceil(4.0f * tMax) + 512);
    ctl.assign((size_t) MarkTracker::kCap, {});
    for (auto* b : { &monoIn, &dryL, &dryR, &leadOut, &toneOut, &busL, &busR }) b->assign(64, 0.0f);
    vocWin.assign(Talkbox::kWin, 0.0f);
    dryDelayL.prepare(latency + 8);
    dryDelayR.prepare(latency + 8);
    // AM: one level per 32 samples, enough history for the latency
    int amSize = 1;
    while (amSize < (latency + 4096) / 32 + 16) amSize <<= 1;
    amRing.assign((size_t) amSize, 0.0f);
    amMask = amSize - 1;
    // crowd: every singer its own person. Values spread evenly (low-discrepancy sequences), so even
    // a small crowd has a low and a high voice, a left and a right one, and no two alike.
    auto frac = [](double x) { return (float) (x - std::floor(x)); };
    auto hash01 = [](uint32_t x) {
        x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
        return (float) (x & 0xFFFFFF) / 16777215.0f;
    };
    auto vdc = [](int k) { float v = 0, b = 0.5f; while (k > 0) { if (k & 1) v += b; b *= 0.5f; k >>= 1; } return v; };
    constexpr float twoPi = 6.2831853f;
    for (int i = 0; i < kMaxSingers; ++i) {
        auto& d = singer[(size_t) i];
        auto h = [&](uint32_t k) { return hash01((uint32_t) i * 7919u + k * 104729u + 17u); };
        d.spread = 2.0f * frac(0.25 + 0.6180339887 * (double) i) - 1.0f;      // vocal tract, -1..1
        d.detune = 2.0f * h(1) - 1.0f;
        d.f1 = 0.05f + 0.18f * h(2); d.p1 = twoPi * h(3);
        d.f2 = 0.17f + 0.38f * h(4); d.p2 = twoPi * h(5);
        d.vibRate = 4.6f + 1.6f * h(6); d.vibPhase = twoPi * h(7);
        d.vibDepth = h(8) < 0.25f ? 0.0f : h(8);
        d.delay = frac(0.3 + 0.7548776662 * (double) i);
        d.dF = 0.07f + 0.22f * h(9); d.dP = twoPi * h(10);
        const int k = i / 2;
        const float m = k == 0 ? 0.85f : 0.2f + 0.8f * vdc(k);
        d.pan = (i % 2 == 0 ? -1.0f : 1.0f) * m;
        d.gain = 0.72f + 0.28f * h(11);
        d.bright = 2.0f * h(12) - 1.0f;
        d.slot = i % kTones;
        d.otherOctave = (i % 5 == 2) || (i % 5 == 4);
        singerDelay[(size_t) i].prepare((int) (0.07 * sr) + 64);
    }
    room.prepare(fsr);
    room.size = 0.6f; room.damping = 0.45f; room.preDelayMs = 18.0f; room.width = 1.0f;
    room.update();
    synth.prepare(sr);
    talkbox.prepare(sr);
    bands.prepare(sr);
    for (auto* s : { &gVoice, &gChoir, &gVoc, &gOut }) s->setRampLength((int) (0.03 * sr));
    limiter.prepare(fsr);
    reset();
}

void Engine::reset() {
    detector.reset();
    marks.reset();
    ring.clear();
    lead.reset();
    for (auto& v : singerVoice) v.reset();
    for (auto& d : singerDelay) d.clear();
    for (auto& d : singer) { d.active = false; d.lp = 0.0f; }
    for (auto& c : ctl) c = {};
    quant.reset();
    corr = 0.0f; corrOn = false;
    pcHist.fill(0.0); pcTotal = 0.0; nextKeyEval = 0.0; keyNow = -1; keyMinor = false;
    keyInUse.store(-1); keyDetected.store(false);
    dryDelayL.clear(); dryDelayR.clear();
    amFollow.reset();
    std::fill(amRing.begin(), amRing.end(), 0.0f);
    flatPrev = 0.0f;
    outHint = 0;
    lastVoicedMidi = lastBentMidi = 0.0f;
    for (auto& b : crowdLp) b.reset();
    choirMix = vocMix = voicedSmooth = 0.0f;
    synth.reset();
    talkbox.reset();
    bands.reset();
    vocHp.reset();
    gVoice.reset(1.0f); gChoir.reset(1.0f); gVoc.reset(1.0f); gOut.reset(1.0f);
    mixSmooth = 1.0f;
    limiter.reset();
    envIn = envOut = 0.0f;
    blockStart = 0;
}

// ------------------------------------------------------------------ modulation helpers
double Engine::cyclesAt(const LfoParams& l, int64_t t, const EngineParams& p) const {
    if (l.sync) {
        const double bpm = p.bpm > 20.0 ? p.bpm : 120.0;
        // input sample t was fed while the host played around its block's position
        const double beats = p.ppqAtBlock + (double) (t - blockStart) / sr * bpm / 60.0;
        const auto& d = divisions()[(size_t) std::clamp(l.division, 0, (int) divisions().size() - 1)];
        return beats / d.beats;
    }
    return (double) t / sr * (double) std::max(0.01f, l.rateHz);
}

float Engine::amAt(int64_t t) const {
    if (t < 0) return 0.0f;
    return amRing[(size_t) ((t / 32) & amMask)];
}

float Engine::modSum(ModTarget target, int64_t t, float markMidi, const EngineParams& p) const {
    float s = 0.0f;
    for (const LfoParams* l : { &p.m1, &p.m2 })
        if (l->on && l->target == target && std::fabs(l->depth) > 1.0e-4f) s += l->depth * lfoValue(*l, cyclesAt(*l, t, p));
    if (p.am.on && p.am.target == target && std::fabs(p.am.depth) > 1.0e-4f) s += p.am.depth * amAt(t);
    if (p.pt.on && p.pt.target == target && std::fabs(p.pt.depth) > 1.0e-4f && markMidi > 0.0f)
        s += p.pt.depth * std::clamp((markMidi - p.pt.centre) / std::max(1.0f, p.pt.range), -1.0f, 1.0f);
    return s;
}

// the key in use: set by hand, or detected from the voice (major / natural minor)
bool Engine::keyOf(const EngineParams& p, int& key, int& scale) const {
    if (p.key >= 0) { key = p.key % 12; scale = std::clamp(p.scale, 0, (int) Scale::Count - 1); return true; }
    if (keyNow >= 0) { key = keyNow; scale = keyMinor ? (int) Scale::NaturalMinor : (int) Scale::Major; return true; }
    key = 0; scale = (int) Scale::Chromatic;
    return false;
}

// intervals (semitones) of the chord tones on `note`
void Engine::chordIntervals(ChoirChord c, float note, bool keyKnown, int key, int scale, int* iv) const {
    switch (c) {
        case ChoirChord::Unison:
        case ChoirChord::UnisonMixed: iv[0] = 0; iv[1] = 0; iv[2] = 0; iv[3] = 0; break;
        case ChoirChord::Octaves: iv[0] = 0; iv[1] = 12; iv[2] = -12; iv[3] = 0; break;
        case ChoirChord::Fifth:   iv[0] = 0; iv[1] = 7; iv[2] = -5; iv[3] = 12; break;
        case ChoirChord::Major:   iv[0] = 0; iv[1] = 4; iv[2] = 7; iv[3] = 12; break;
        case ChoirChord::Minor:   iv[0] = 0; iv[1] = 3; iv[2] = 7; iv[3] = 12; break;
        case ChoirChord::Sus4:    iv[0] = 0; iv[1] = 5; iv[2] = 7; iv[3] = 12; break;
        case ChoirChord::Seventh: iv[0] = 0; iv[1] = 4; iv[2] = 7; iv[3] = 10; break;
        case ChoirChord::Scale: default: {
            if (!keyKnown) { iv[0] = 0; iv[1] = 4; iv[2] = 7; iv[3] = 12; break; }   // key not known yet: a major chord
            // a third and a fifth inside the key, counted from the key note nearest to the sung note
            // (the interval is then applied to the real sung pitch: the singer's intonation is kept)
            const uint16_t mask = transposeMask(scaleMask((Scale) scale), key);
            const int n = nearestInMask(note, mask);
            iv[0] = 0;
            iv[1] = stepInMask(n, 2, mask) - n;
            iv[2] = stepInMask(n, 4, mask) - n;
            iv[3] = 12;
            break;
        }
    }
}

// key detection: how long each note of the scale is sung, against the major and minor key profiles
// (Krumhansl-Kessler). Decided on the input time of the marks, so it never depends on the host blocks.
void Engine::observeKey(const PitchMark& m) {
    if (m.voiced && m.midi > 0.0f && m.clarity > 0.6f) {
        const int n = (int) std::lround(m.midi);
        const float dev = std::fabs(m.midi - (float) n);
        const double w = (double) m.period / sr * (double) std::max(0.0f, 1.0f - 2.5f * dev);   // slides count less
        pcHist[(size_t) (((n % 12) + 12) % 12)] += w;
        pcTotal += w;
    }
    if (m.pos < nextKeyEval) return;
    nextKeyEval = m.pos + 0.25 * sr;
    const double fade = std::exp(-0.25 / 25.0);
    for (auto& h : pcHist) h *= fade;
    pcTotal *= fade;
    if (pcTotal < 2.0) return;                                   // about 2 s of singing first
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corrWith = [&](const double* prof, int key) {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += pcHist[(size_t) ((i + key) % 12)]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) {
            const double x = pcHist[(size_t) ((i + key) % 12)] - mx, y = prof[i] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return sxy / std::sqrt(sxx * syy + 1e-12);
    };
    int bestKey = 0; bool bestMinor = false; double best = -2.0, current = -2.0;
    for (int k = 0; k < 12; ++k)
        for (int mi = 0; mi < 2; ++mi) {
            const double c = corrWith(mi ? mnr : maj, k);
            if (c > best) { best = c; bestKey = k; bestMinor = mi != 0; }
            if (k == keyNow && (mi != 0) == keyMinor) current = c;
        }
    if (keyNow < 0 || ((bestKey != keyNow || bestMinor != keyMinor) && best > current + 0.05)) {
        keyNow = bestKey;
        keyMinor = bestMinor;
    }
}

// ------------------------------------------------------------------ per pitch mark
void Engine::controlMark(int64_t k, const PitchMark& m, const EngineParams& p) {
    auto& c = ctl[(size_t) (k & (MarkTracker::kCap - 1))];
    const int64_t t = (int64_t) m.pos;
    observeKey(m);
    int key = 0, scale = 0;
    const bool keyKnown = keyOf(p, key, scale);
    float shift = std::clamp(p.pitch + 12.0f * modSum(ModTarget::Pitch, t, m.voiced ? m.midi : 0.0f, p), -24.0f, 24.0f);
    float bent = 0.0f;
    if (m.voiced && m.midi > 0.0f) {
        if (p.flatten) {
            // the whole voice on one note (the pitch knob and the modulations still move it)
            const float target = p.flattenNote;
            flatPrev = flatPrev <= 0.0f ? target : flatPrev + (target - flatPrev) * 0.5f;
            shift += flatPrev - m.midi;
            corrOn = false;
        } else {
            flatPrev = 0.0f;
            if (p.correct) {
                // Autotune: the note goes to the nearest note of the key (chromatic while the key is not known)
                const float sung = m.midi + shift;
                const uint16_t mask = keyKnown ? transposeMask(scaleMask((Scale) scale), key) : (uint16_t) 0xFFF;
                const float want = (float) quant.process(sung, mask) - sung;
                const float a = 1.0f - std::exp(-m.period / (0.004f * (float) sr));
                corr = corrOn ? corr + (want - corr) * a : want;
                corrOn = true;
                shift += corr;
            } else {
                corrOn = false;
            }
        }
        bent = m.midi + shift;
    }
    c[0] = { shift, 1.0f };

    // ---- crowd: every singer follows the melody (and its slides) with its own little habits
    int iv[kTones];
    chordIntervals(p.choirChord, bent > 0.0f ? bent : 60.0f, keyKnown, key, scale, iv);
    if (bent > 0.0f) mixedUp = bent < 57.0f;                    // low singer: the others an octave up
    const float hum = p.choirHuman;
    const double ts = (double) t / sr;
    constexpr double twoPi = 6.283185307179586;
    for (int i = 0; i < kMaxSingers; ++i) {
        const Singer& d = singer[(size_t) i];
        float st = (float) iv[d.slot];
        if (p.choirChord == ChoirChord::UnisonMixed && d.otherOctave) st = mixedUp ? 12.0f : -12.0f;
        const float cents = d.detune * (2.0f + 16.0f * hum)
                          + (float) (0.6 * std::sin(twoPi * d.f1 * ts + d.p1) + 0.4 * std::sin(twoPi * d.f2 * ts + d.p2)) * (1.5f + 9.0f * hum)
                          + d.vibDepth * (float) std::sin(twoPi * d.vibRate * ts + d.vibPhase) * (3.0f + 12.0f * hum);
        c[(size_t) (1 + i)] = { std::clamp(shift + st + 0.01f * cents, -36.0f, 36.0f), 1.0f };
    }
    if (m.voiced && bent > 0.0f)
        for (int j = 0; j < kTones; ++j) choirNotes[j].store(bent + (float) iv[j], std::memory_order_relaxed);
}

// ------------------------------------------------------------------ audio
void Engine::process(const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                     const EngineParams& p, const int* midiNotes, int numMidiNotes) {
    blockStart = ring.written;
    amFollow.set(p.am.attackMs, p.am.releaseMs, (float) sr);
    gVoice.setTarget(p.voiceOn ? dbToGain(p.voiceDb) : 0.0f);
    gChoir.setTarget(dbToGain(p.choirDb));
    gVoc.setTarget(dbToGain(p.vocDb));
    gOut.setTarget(dbToGain(p.outDb));
    limiter.enabled = p.limiter;
    if (std::fabs(room.size - (0.35f + 0.5f * p.choirDistance)) > 0.01f) {
        room.size = 0.35f + 0.5f * p.choirDistance;
        room.update();
    }
    int done = 0;
    float peakIn = 0.0f, peakOut = 0.0f;
    while (done < numSamples) {
        const int n = std::min(64, numSamples - done);
        for (int i = 0; i < n; ++i) {
            const float l = in[0][done + i];
            const float r = numIn > 1 ? in[1][done + i] : l;
            dryL[(size_t) i] = l; dryR[(size_t) i] = r;
            monoIn[(size_t) i] = numIn > 1 ? 0.5f * (l + r) : l;
            peakIn = std::max(peakIn, std::max(std::fabs(l), std::fabs(r)));
        }
        processChunk(n, p, midiNotes, numMidiNotes);
        for (int i = 0; i < n; ++i) {
            float l = busL[(size_t) i], r = busR[(size_t) i];
            limiter.process(l, r);
            if (!std::isfinite(l) || !std::isfinite(r)) { l = r = 0.0f; }
            peakOut = std::max(peakOut, std::max(std::fabs(l), std::fabs(r)));
            if (numOut > 1) { out[0][done + i] = l; out[1][done + i] = r; }
            else out[0][done + i] = 0.5f * (l + r);
        }
        done += n;
    }
    const float decay = std::exp(-(float) numSamples / (0.3f * (float) sr));
    envIn = std::max(peakIn, envIn * decay);
    envOut = std::max(peakOut, envOut * decay);
    meterIn.store(gainToDb(envIn));
    meterOut.store(gainToDb(envOut));
}

void Engine::processChunk(int n, const EngineParams& p, const int* midiNotes, int numMidiNotes) {
    const float fsr = (float) sr;
    const float* mono = monoIn.data();
    // AM follower on the input, stored by input time
    for (int i = 0; i < n; ++i) {
        amFollow.push(mono[i]);
        const int64_t t = ring.written + i;
        if ((t & 31) == 31) amRing[(size_t) ((t / 32) & amMask)] = amFollow.value(p.am.sensitivity);
    }
    // analysis: one mark per period, each controlled as soon as it exists
    ring.push(mono, n);
    detector.push(mono, n);
    marks.run(ring, detector, [&](int64_t k, const PitchMark& m) { controlMark(k, m, p); });

    const int64_t o = ring.written - n - latency;   // input time of this chunk's first output sample
    auto ctlOf = [this](int idx) {
        return [this, idx](int64_t k) { return ctl[(size_t) (k & (MarkTracker::kCap - 1))][(size_t) idx]; };
    };

    // pitch near the output (PT on formant / mix, vocoder following the voice)
    bool voicedOut = false;
    float markMidi = 0.0f, markShift = 0.0f;
    {
        const int64_t cnt = marks.size();
        if (cnt > 0) {
            const double t = (double) o + 0.5 * n;
            int64_t k = std::clamp(outHint, marks.oldest(), cnt - 1);
            while (k + 1 < cnt && std::fabs(marks[k + 1].pos - t) <= std::fabs(marks[k].pos - t)) ++k;
            outHint = k;
            const PitchMark& m = marks[k];
            if (m.voiced && m.midi > 0.0f) {
                voicedOut = true;
                markMidi = m.midi;
                markShift = ctl[(size_t) (k & (MarkTracker::kCap - 1))][0].shift;
                lastVoicedMidi = markMidi;
                lastBentMidi = markMidi + markShift;
            }
        }
    }
    const float vTarget = voicedOut ? 1.0f : 0.0f;
    voicedSmooth += (vTarget - voicedSmooth) * std::min(1.0f, (float) n / (0.008f * fsr));

    // ---- bent voice
    const float fMod = 12.0f * modSum(ModTarget::Formant, o, markMidi, p);
    const float formantSt = std::clamp(p.formant + fMod, -12.0f, 12.0f);
    lead.render(o, n, marks, ring, std::exp2(formantSt / 12.0f), ctlOf(0), leadOut.data());

    // ---- mix (modulated), output levels
    const float mixT = std::clamp(p.mix + modSum(ModTarget::Mix, o, markMidi, p), 0.0f, 1.0f);
    const float mix0 = mixSmooth;
    mixSmooth += (mixT - mixSmooth) * std::min(1.0f, (float) n / (0.01f * fsr));
    const float choirModDb = 24.0f * modSum(ModTarget::Choir, o, markMidi, p);
    const float vocModDb = 24.0f * modSum(ModTarget::Vocoder, o, markMidi, p);

    for (int i = 0; i < n; ++i) {
        // the dry signal, delayed like everything else
        dryDelayL.push(dryL[(size_t) i]);
        dryDelayR.push(dryR[(size_t) i]);
        dryL[(size_t) i] = dryDelayL.readInt(latency + 1);
        dryR[(size_t) i] = dryDelayR.readInt(latency + 1);
        const float gv = gVoice.next();
        busL[(size_t) i] = leadOut[(size_t) i] * gv;
        busR[(size_t) i] = busL[(size_t) i];
    }

    // ---- crowd: one voice per singer
    const float cTarget = p.choirOn ? 1.0f : 0.0f;
    const float c0 = choirMix;
    choirMix += (cTarget - choirMix) * std::min(1.0f, (float) n / (0.03f * fsr));
    if (p.choirOn || c0 > 1.0e-4f) {
        const int nS = std::clamp(p.choirSingers, 2, kMaxSingers);
        const bool doubling = nS <= 4;
        const float norm = 1.25f / std::sqrt((float) nS);
        const float cg = dbToGain(p.choirDb + choirModDb) / dbToGain(p.choirDb);
        const float var = p.choirVariety, hum = p.choirHuman;
        // colour: a gentle tilt around 1.6 kHz, darker or brighter for each singer
        const float lpA = 1.0f - std::exp(-6.2831853f * 1600.0f / fsr);
        const double to = (double) o / sr;
        std::array<float, 64> cl {}, cr {};
        for (int i = 0; i < kMaxSingers; ++i) {
            Singer& d = singer[(size_t) i];
            if (i >= nS) {
                if (d.active) { singerVoice[(size_t) i].reset(); singerDelay[(size_t) i].clear(); d.lp = 0.0f; d.active = false; }
                continue;
            }
            d.active = true;
            // vocal tract: from a small to a big person; the octave singers of "hommes + femmes" get the
            // mouth that goes with their octave
            float fst = formantSt + d.spread * (0.4f + 3.6f * var);
            if (p.choirChord == ChoirChord::UnisonMixed && d.otherOctave) fst += mixedUp ? 2.5f : -2.5f;
            fst = std::clamp(fst, -12.0f, 12.0f);
            singerVoice[(size_t) i].render(o, n, marks, ring, std::exp2(fst / 12.0f), ctlOf(1 + i), toneOut.data());
            // timing: a doubled voice stays tight, a crowd is looser
            const float baseMs = 2.0f + (doubling ? (5.0f + 13.0f * hum) : (6.0f + 30.0f * hum)) * d.delay;
            const float modMs = (0.3f + 1.5f * hum) * (float) std::sin(6.283185307 * d.dF * to + d.dP);
            const float dSamples = std::max(2.0f, (baseMs + modMs) * 0.001f * fsr);
            const float tilt = 1.0f + d.bright * 0.6f * var;
            const float pan = d.pan * p.choirWidth;
            const float g = d.gain * norm;
            const float gl = g * std::sqrt(0.5f * (1.0f - pan)), gr = g * std::sqrt(0.5f * (1.0f + pan));
            // place: level and a small time difference between the ears (the far ear hears it later)
            const float itd = std::fabs(pan) * 0.0006f * fsr;
            const float dL = dSamples + (pan > 0.0f ? itd : 0.0f), dR = dSamples + (pan < 0.0f ? itd : 0.0f);
            auto& dl = singerDelay[(size_t) i];
            for (int j = 0; j < n; ++j) {
                const float x = toneOut[(size_t) j];
                d.lp += lpA * (x - d.lp);
                dl.push(d.lp + tilt * (x - d.lp));
                cl[(size_t) j] += dl.read(dL) * gl;
                cr[(size_t) j] += dl.read(dR) * gr;
            }
        }
        // distance: further away = darker, more room, a little quieter
        const float dist = p.choirDistance;
        const float lpHz = 15000.0f - 8000.0f * dist;
        crowdLp[0].set(Biquad::LowPass, lpHz, 0.7f, 0, fsr);
        crowdLp[1].set(Biquad::LowPass, lpHz, 0.7f, 0, fsr);
        const float wet = 0.04f + 0.55f * dist * dist, direct = 1.0f - 0.35f * dist;
        for (int i = 0; i < n; ++i) {
            const float a = c0 + (choirMix - c0) * (float) (i + 1) / (float) n;
            float l = crowdLp[0].process(cl[(size_t) i]), r = crowdLp[1].process(cr[(size_t) i]);
            float rl = 0, rr = 0;
            room.process(l, r, rl, rr);
            const float g = gChoir.next() * cg * a;
            busL[(size_t) i] += (l * direct + rl * wet) * g;
            busR[(size_t) i] += (r * direct + rr * wet) * g;
        }
    } else {
        for (int i = 0; i < kMaxSingers; ++i) {
            Singer& d = singer[(size_t) i];
            if (d.active) { singerVoice[(size_t) i].reset(); singerDelay[(size_t) i].clear(); d.lp = 0.0f; d.active = false; }
        }
        for (int i = 0; i < n; ++i) gChoir.next();
    }

    // ---- vocoder / talkbox
    const float vT = p.vocOn ? 1.0f : 0.0f;
    const float v0 = vocMix;
    vocMix += (vT - vocMix) * std::min(1.0f, (float) n / (0.03f * fsr));
    if (p.vocOn || v0 > 1.0e-4f) {
        // notes of the carrier
        float notes[CarrierSynth::kVoices];
        int count = 0;
        const int oct = 12 * std::clamp(p.vocOctave, -2, 1);
        if (p.vocSource == VocSource::Midi && numMidiNotes > 0) {
            for (int i = 0; i < numMidiNotes && count < CarrierSynth::kVoices; ++i) notes[count++] = (float) (midiNotes[i] + oct);
        } else if (lastBentMidi > 0.0f) {
            // the note being sung (after Hauteur / Flatten / Autotune), followed exactly: slides,
            // vibrato and the singer's own intonation; the chord is built on it
            int key = 0, scale = 0;
            const bool keyKnown = keyOf(p, key, scale);
            const float root = (p.correct || p.flatten ? (float) std::lround(lastBentMidi) : lastBentMidi) + (float) oct;
            notes[count++] = root;
            if (p.vocSource == VocSource::Chord) {
                int iv[kTones];
                const ChoirChord ch = (p.vocChord == ChoirChord::Unison || p.vocChord == ChoirChord::UnisonMixed) ? ChoirChord::Major : p.vocChord;
                chordIntervals(ch, root, keyKnown, key, scale, iv);
                for (int j = 1; j < kTones && count < CarrierSynth::kVoices; ++j)
                    if (iv[j] != 0 && iv[j] != 12) notes[count++] = root + (float) iv[j];
                notes[count++] = root - 12.0f;                 // a bass under the chord
            }
        }
        if (p.vocSource == VocSource::Midi && numMidiNotes > 0) synth.setNotes(notes, count, p.vocGlideMs);
        else synth.setContinuous(notes, count, 6.0f);
        vocPlaying.store(synth.playing());
        // the voice around this chunk, for the mouth
        const int64_t c = o + n / 2 - Talkbox::kWin / 2;
        for (int i = 0; i < Talkbox::kWin; ++i) vocWin[(size_t) i] = c + i >= 0 ? ring.at(c + i) : 0.0f;
        if (p.vocType == VocType::Talkbox) talkbox.analyse(vocWin.data());
        vocHp.set(Biquad::HighPass, 3500.0f, 0.7f, 0, fsr);
        const float vg = dbToGain(p.vocDb + vocModDb) / dbToGain(p.vocDb);
        for (int i = 0; i < n; ++i) {
            const float carrier = synth.next(p.vocTimbre, p.vocDetune);
            noiseState = noiseState * 1664525u + 1013904223u;
            const float noise = ((float) (noiseState >> 9) / 4194304.0f - 1.0f) * p.vocSibilance;
            const float vs = voicedSmooth;
            const float voice = o + i >= 0 ? ring.at(o + i) : 0.0f;
            float y = 0.0f;
            if (p.vocType == VocType::Talkbox) y = 0.55f * talkbox.process(carrier, noise, vs, (float) (i + 1) / (float) n);
            else y = bands.process(voice, carrier, noise, vs);
            // consonants: a touch of the real "s" so the words stay clear
            y += vocHp.process(voice) * (1.0f - vs) * p.vocSibilance * 0.8f;
            const float a = v0 + (vocMix - v0) * (float) (i + 1) / (float) n;
            const float g = gVoc.next() * vg * a;
            busL[(size_t) i] += y * g;
            busR[(size_t) i] += y * g;
        }
    } else {
        synth.setNotes(nullptr, 0, 0.0f);
        vocPlaying.store(0);
        for (int i = 0; i < n; ++i) gVoc.next();
    }

    // ---- dry / wet, output
    for (int i = 0; i < n; ++i) {
        const float m = mix0 + (mixSmooth - mix0) * (float) (i + 1) / (float) n;
        const float dl = dryL[(size_t) i], dr = dryR[(size_t) i];
        const float g = gOut.next();
        busL[(size_t) i] = (dl * (1.0f - m) + busL[(size_t) i] * m) * g;
        busR[(size_t) i] = (dr * (1.0f - m) + busR[(size_t) i] * m) * g;
    }

    // display values
    {
        int key = 0, scale = 0;
        const bool known = keyOf(p, key, scale);
        keyInUse.store(known ? key : -1);
        scaleInUse.store(scale);
        keyDetected.store(p.key < 0 && known);
    }
    sungMidi.store(voicedOut ? markMidi : 0.0f);
    outMidi.store(voicedOut ? markMidi + markShift : 0.0f);
    pitchNow.store(markShift);
    formantNow.store(formantSt);
    mixNow.store(mixSmooth);
    modNow[0].store(p.m1.on ? lfoValue(p.m1, cyclesAt(p.m1, o, p)) : 0.0f);
    modNow[1].store(p.m2.on ? lfoValue(p.m2, cyclesAt(p.m2, o, p)) : 0.0f);
    modNow[2].store(p.am.on ? amAt(o) : 0.0f);
    modNow[3].store(p.pt.on && markMidi > 0 ? std::clamp((markMidi - p.pt.centre) / std::max(1.0f, p.pt.range), -1.0f, 1.0f) : 0.0f);
}

} // namespace kossam
