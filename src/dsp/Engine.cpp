// KoraVox — vocal harmonizer / doubler / pitch-correction engine
#include "Engine.h"
#include <cmath>

namespace koravox {

Engine::Engine() {
    for (auto& t : voiceTargets) t.store(0.0f);
    for (auto& h : keyHist) h.store(0.0f);
}
Engine::~Engine() = default;

void Engine::prepare(double sampleRate, int maxBlockSize) {
    sr = sampleRate;
    maxBlock = std::max(1, maxBlockSize);
    const float fsr = (float) sr;

    detector.prepare(sr);
    marks.prepare(sr, detector.maxLagSamples());
    const float tMax = marks.maxPeriod();
    // Output time = input time - latency. A grain needed for output sample t comes from a mark at
    // most ~2 periods later, and that mark is analysed once `lookahead` more input has arrived.
    latency = marks.lookahead() + (int) std::ceil(2.0f * tMax) + 2;
    ring.prepare(latency + 64 + (int) std::ceil(4.0f * tMax) + 256);
    leadVoice.prepare((int) std::ceil(4.0f * tMax) + 512);
    for (auto& v : voices) v.prepare((int) std::ceil(4.0f * tMax) + 512);
    ctl.assign((size_t) MarkTracker::kCap, std::array<GrainControl, kCtl> {});

    for (auto* b : { &monoIn, &dryL, &dryR, &leadOut, &voiceOut, &busL, &busR }) b->assign(64, 0.0f);

    const int extra = (int) (0.12 * sr);
    dryDelayL.prepare(latency + 8);
    dryDelayR.prepare(latency + 8);
    monoDelay.prepare(latency + extra);
    for (auto& d : voiceDelay) d.prepare(extra);

    for (int i = 0; i < kNumVoices; ++i) {
        driftPitch[(size_t) i].seed(101u + (unsigned) i * 17u);
        driftPitch[(size_t) i].setRate(0.25f + 0.05f * (float) i, fsr);
        driftTime[(size_t) i].seed(907u + (unsigned) i * 29u);
        driftTime[(size_t) i].setRate(0.15f + 0.03f * (float) i, fsr);
    }
    dblMod[0].seed(4242u); dblMod[0].setRate(0.7f, fsr);
    dblMod[1].seed(1717u); dblMod[1].setRate(0.9f, fsr);

    const int ramp = (int) (0.03 * sr);
    for (auto* s : { &gLead, &gDouble, &gHarm, &gIn, &gOut, &gMix, &gEqWet, &gCompWet, &gEcho, &gRev }) s->setRampLength(ramp);

    eq.reset();
    deEsser.prepare(fsr);
    comp.prepare(fsr);
    echo.prepare(fsr);
    reverb.prepare(fsr);
    limiter.prepare(fsr);
    lissage.prepare(fsr);
    leveler.prepare(fsr);
    velvet.prepare(fsr);
    lastRevSize = lastRevDamp = -1;
    reset();
}

void Engine::reset() {
    detector.reset();
    ring.clear();
    marks.reset();
    leadVoice.reset();
    for (auto& v : voices) v.reset();
    for (auto& c : ctl) c = std::array<GrainControl, kCtl> {};
    dryDelayL.clear(); dryDelayR.clear(); monoDelay.clear();
    for (auto& d : voiceDelay) d.clear();
    leadQuant.reset(); harmQuant.reset(); chromQuant.reset();
    lastLeadNote = -1000;
    leadSvf1 = leadSvf2 = 0;
    leadCorr = 0; noteAge = 0; unvoicedTime = 1.0f;
    hasPitch = false; lastMidi = 0;
    voiceShiftSmooth.fill(0); voiceShiftInit.fill(false);
    voiceGainCtl.fill(0); voiceWasOn.fill(false); voiceTail.fill(0);
    voiceDelaySmooth.fill(0);
    dblDelaySmooth.fill(0);
    leadProcMix = 0; leadVoicedMix = 0; outHint = 0;
    gLead.reset(1); gDouble.reset(0); gHarm.reset(1); gIn.reset(1); gOut.reset(1); gMix.reset(1);
    eq.reset(); deEsser.reset(); comp.reset(); echo.reset(); reverb.reset(); limiter.reset();
    gEqWet.reset(1); gCompWet.reset(1); gEcho.reset(0); gRev.reset(0);
    lissage.reset(); leveler.reset(); velvet.reset();
    envIn = envOut = 0;
}

int Engine::lateGrains() const {
    int n = leadVoice.lateGrains;
    for (auto& v : voices) n += v.lateGrains;
    return n;
}

bool Engine::computeHarmonyShift(const EngineParams& p, int vi, float midi, int nScale, int nChrom,
                                 const int* midiNotes, int numMidiNotes, float& shiftOut) {
    const VoiceParams& v = p.voices[(size_t) vi];
    switch (p.mode) {
        case HarmonyMode::Fixed:
            shiftOut = (float) v.interval;
            return true;
        case HarmonyMode::Scale: {
            if (nScale < -100) return false;
            uint16_t mask = transposeMask(scaleMask(p.scale), p.key);
            int t = stepInMask(nScale, v.interval, mask);
            shiftOut = (float) (t - nScale) + p.harmonySnap * ((float) nScale - midi);
            break;
        }
        case HarmonyMode::Chord: {
            if (nChrom < -100) return false;
            uint16_t mask = transposeMask(chordMask(p.chord), p.chordRoot);
            int t = stepInMask(nChrom, v.interval, mask);
            shiftOut = (float) (t - nChrom) + p.harmonySnap * ((float) nChrom - midi);
            break;
        }
        case HarmonyMode::Midi:
        default: {
            if (vi >= numMidiNotes || midi <= 0) return false;
            float s = (float) midiNotes[vi] - midi;
            // keep the shift musical: fold extreme shifts by octaves
            while (s > 24.0f) s -= 12.0f;
            while (s < -24.0f) s += 12.0f;
            shiftOut = s;
            break;
        }
    }
    shiftOut = std::clamp(shiftOut, -24.0f, 24.0f);
    return true;
}

// ---------------------------------------------------------------------------------------------
// Key detection: Krumhansl-Kessler key profiles correlated with the histogram of sung notes.
KeyEstimate Engine::estimateKey(const float* h) {
    static const float major[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float minor[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    KeyEstimate r;
    float total = 0;
    for (int i = 0; i < 12; ++i) total += std::max(0.0f, h[i]);
    r.seconds = total;
    if (total < 1.5f) return r;
    auto pearson = [&](const float* prof, int key) {
        float mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += h[(i + key) % 12]; my += prof[i]; }
        mx /= 12; my /= 12;
        float sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) {
            float a = h[(i + key) % 12] - mx, b = prof[i] - my;
            sxy += a * b; sxx += a * a; syy += b * b;
        }
        return sxy / std::sqrt(sxx * syy + 1e-12f);
    };
    float c[24];
    int best = 0;
    for (int k = 0; k < 24; ++k) {
        c[k] = pearson(k < 12 ? major : minor, k % 12);
        if (c[k] > c[best]) best = k;
    }
    // the relative major/minor uses the same notes: it is not a competitor for the harmonies
    const int relative = best < 12 ? 12 + (best + 9) % 12 : (best - 12 + 3) % 12;
    float second = -1;
    for (int k = 0; k < 24; ++k) if (k != best && k != relative) second = std::max(second, c[k]);
    r.key = best % 12;
    r.minor = best >= 12;
    r.confidence = std::clamp(c[best], 0.0f, 1.0f) * std::clamp(0.35f + (c[best] - second) / 0.2f, 0.0f, 1.0f)
                   * std::clamp(total / 6.0f, 0.3f, 1.0f);
    return r;
}

KeyEstimate Engine::getKeyEstimate() const {
    float h[12];
    for (int i = 0; i < 12; ++i) h[i] = keyHist[(size_t) i].load(std::memory_order_relaxed);
    return estimateKey(h);
}

// ---------------------------------------------------------------------------------------------
// Control of every voice for one pitch mark (called once per period, in time order).
void Engine::controlMark(int64_t k, const PitchMark& m, const EngineParams& p, const int* midiNotes, int numMidiNotes) {
    const float fsr = (float) sr;
    const float dt = std::max(1.0f, m.prevSpacing) / fsr;
    const uint16_t keyMask = transposeMask(scaleMask(p.scale), p.key);

    int nScale = -1000, nChrom = -1000;
    if (m.voiced) {
        hasPitch = true;
        lastMidi = m.midi;
        nScale = harmQuant.process(m.midi, keyMask);
        nChrom = chromQuant.process(m.midi, 0xFFF);
    } else if (hasPitch) {
        nScale = harmQuant.current; nChrom = chromQuant.current;
    }
    detectedMidi.store(m.voiced ? m.midi : 0.0f);
    detectedVoiced.store(m.voiced);

    // key detection: in-tune, clearly pitched periods count most
    if (m.voiced && keyListening.load(std::memory_order_relaxed)) {
        const int nr = (int) std::lround(m.midi);
        const float dev = std::fabs(m.midi - (float) nr);
        const float w = dt * std::max(0.0f, 1.0f - 2.5f * dev) * std::clamp((m.clarity - 0.5f) / 0.4f, 0.0f, 1.0f);
        auto& slot = keyHist[(size_t) (((nr % 12) + 12) % 12)];
        slot.store(slot.load(std::memory_order_relaxed) + w, std::memory_order_relaxed);
    }

    auto& c = ctl[(size_t) (k & (MarkTracker::kCap - 1))];

    // ---- lead: Auto-Tune style pitch correction
    //  d    = deviation of this period from the target note (semitones)
    //  vibC = the vibrato part of the sung pitch (pitch minus its 2.5 Hz low-pass), scaled by the
    //         Vibrato control before correction (100 % = untouched)
    //  The correction follows the deviation through a one-pole filter whose time constant is the
    //  retune speed (classic Auto-Tune behaviour: 0 ms = instant / robot, slower = natural).
    //  "Naturel" slows it down on held notes only; Flex-Tune corrects only near the target note.
    float leadShift = p.leadPitch;
    if (m.voiced) {
        const int target = leadQuant.process(m.midi, keyMask);
        const bool onset = unvoicedTime > 0.04f;
        if (onset || std::fabs(m.midi - leadSvf2) > 1.0f) { leadSvf1 = 0; leadSvf2 = m.midi; }
        else {
            const float g = std::tan(kPi * 2.5f * std::min(dt, 0.05f)), k2 = 1.41421356f;
            const float a1 = 1.0f / (1.0f + g * (g + k2)), a2 = g * a1, a3 = g * a2;
            const float v3 = m.midi - leadSvf2;
            const float v1 = a1 * leadSvf1 + a2 * v3;
            const float v2 = leadSvf2 + a2 * leadSvf1 + a3 * v3;
            leadSvf1 = 2.0f * v1 - leadSvf1;
            leadSvf2 = 2.0f * v2 - leadSvf2;
        }
        const float vibC = std::clamp(m.midi - leadSvf2, -1.0f, 1.0f);
        const float vibAdd = (std::clamp(p.vibrato, 0.0f, 2.0f) - 1.0f) * vibC;

        if (onset || target != lastLeadNote) noteAge = 0;
        lastLeadNote = target;
        unvoicedTime = 0;
        noteAge += dt;

        const float d = m.midi - (float) target;
        float w = 1.0f;
        if (p.flexTune > 0.001f) {
            const float z = 0.6f - 0.55f * std::clamp(p.flexTune, 0.0f, 1.0f);
            const float u = std::clamp((std::fabs(d) - z) / 0.25f, 0.0f, 1.0f);
            w = 1.0f - u * u * (3.0f - 2.0f * u);
        }
        const float ct = std::clamp(w * (d + vibAdd), -2.0f, 2.0f);
        const float held = std::clamp((noteAge - 0.08f) / 0.25f, 0.0f, 1.0f);
        const float tau = 0.001f * std::max(0.0f, p.retuneMs) + std::clamp(p.tuneHumanize, 0.0f, 1.0f) * held * 0.25f;
        const float aC = tau > 1.0e-4f ? std::exp(-dt / tau) : 0.0f;
        leadCorr = onset ? ct : aC * leadCorr + (1.0f - aC) * ct;
        const float pitchChange = vibAdd - std::clamp(p.correction, 0.0f, 1.0f) * leadCorr;
        leadShift = p.leadPitch + pitchChange;
        correctedMidi.store(m.midi + pitchChange);
    } else {
        unvoicedTime += dt;
        correctedMidi.store(0.0f);
    }
    c[0] = { leadShift, 1.0f };

    // ---- harmony voices
    const float glideA = std::exp(-dt / (0.001f * std::max(p.glideMs, 3.0f)));
    const float gateUnvoiced = 1.0f - std::clamp(p.sibilanceGate, 0.0f, 1.0f);
    const float gA = std::exp(-dt / 0.012f);
    const int stepSamples = std::max(1, (int) std::lround(m.prevSpacing));
    for (int vi = 0; vi < kNumVoices; ++vi) {
        const VoiceParams& v = p.voices[(size_t) vi];
        float shift = 0;
        const float midiNow = m.voiced ? m.midi : lastMidi;
        const bool active = v.on && computeHarmonyShift(p, vi, midiNow, nScale, nChrom, midiNotes, numMidiNotes, shift);
        float& sm = voiceShiftSmooth[(size_t) vi];
        if (active) {
            if (!voiceShiftInit[(size_t) vi]) { sm = shift; voiceShiftInit[(size_t) vi] = true; }
            if (m.voiced) sm = glideA * sm + (1.0f - glideA) * shift;
        }
        const float drift = driftPitch[(size_t) vi].advance(stepSamples) * p.humanize * 10.0f; // cents
        const float gTarget = active ? (m.voiced ? 1.0f : gateUnvoiced) : 0.0f;
        float& g = voiceGainCtl[(size_t) vi];
        g = gA * g + (1.0f - gA) * gTarget;
        if (gTarget == 0.0f && g < 1.0e-4f) g = 0.0f;
        c[(size_t) vi + 1] = { sm + (v.detuneCents + drift) * 0.01f, g };
        voiceTargets[vi].store(active && hasPitch ? lastMidi + sm : 0.0f);
    }
}

// ---------------------------------------------------------------------------------------------
void Engine::process(const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                     const EngineParams& p, const int* midiNotes, int numMidiNotes) {
    // per-block parameter updates
    gIn.setTarget(dbToGain(p.inputDb));
    gOut.setTarget(dbToGain(p.outputDb));
    gLead.setTarget(p.leadMute ? 0.0f : dbToGain(p.leadLevelDb));
    gDouble.setTarget(p.doubleLevelDb <= -59.9f ? 0.0f : dbToGain(p.doubleLevelDb));
    gHarm.setTarget(dbToGain(p.harmonyLevelDb));
    gMix.setTarget(std::clamp(p.mix, 0.0f, 1.0f));

    eq.hpHz = p.hpfHz; eq.lowDb = p.lowDb; eq.mudDb = p.mudDb; eq.presDb = p.presenceDb; eq.airDb = p.airDb;
    eq.update((float) sr);
    deEsser.amount = p.deEss;
    gEqWet.setTarget(p.eqOn ? 1.0f : 0.0f);
    lissage.amount = p.smoothOn ? std::clamp(p.smoothAmount, 0.0f, 1.0f) : 0.0f;
    lissage.finesse = p.smoothFinesse;
    leveler.amount = p.smoothOn ? std::clamp(p.leveler, 0.0f, 1.0f) : 0.0f;
    velvet.amount = p.smoothOn ? std::clamp(p.velvet, 0.0f, 1.0f) : 0.0f;
    // the compressor always runs; its switch crossfades between compressed and uncompressed
    gCompWet.setTarget(p.compOn ? 1.0f : 0.0f);
    gEcho.setTarget(p.spaceOn ? std::max(p.echoMix, 0.0f) : 0.0f);
    gRev.setTarget(p.spaceOn ? std::max(p.reverbMix, 0.0f) : 0.0f);
    comp.enabled = true; comp.threshDb = p.compThreshDb; comp.ratio = p.compRatio;
    comp.attackMs = p.compAttackMs; comp.releaseMs = p.compReleaseMs; comp.makeupDb = p.compMakeupDb;
    comp.update();
    static const float divisionBeats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 2.0f / 3.0f, 1.0f / 3.0f };
    int di = std::clamp(p.echoDivision, 0, 7);
    double bpm = p.bpm > 20.0 ? p.bpm : 120.0;
    echo.setTimeSeconds((float) (60.0 / bpm * divisionBeats[di]));
    echo.feedback = std::clamp(p.echoFeedback, 0.0f, 0.95f);
    echo.pingPong = p.echoPingPong ? 1.0f : 0.0f;
    if (p.reverbSize != lastRevSize || p.reverbDamp != lastRevDamp) {
        reverb.size = p.reverbSize; reverb.damping = p.reverbDamp;
        reverb.update();
        lastRevSize = p.reverbSize; lastRevDamp = p.reverbDamp;
    }
    reverb.preDelayMs = p.reverbPreMs;
    reverb.width = p.reverbWidth;
    limiter.enabled = p.limiterOn;

    int done = 0;
    while (done < numSamples) {
        const int n = std::min(64, numSamples - done);
        // gather input for this chunk (in & out may alias, so copy first)
        float peakIn = 0;
        for (int i = 0; i < n; ++i) {
            float g = gIn.next();
            float l = in[0][done + i] * g;
            float r = (numIn > 1 ? in[1][done + i] : in[0][done + i]) * g;
            dryL[(size_t) i] = l; dryR[(size_t) i] = r;
            monoIn[(size_t) i] = numIn > 1 ? 0.5f * (l + r) : l;
            peakIn = std::max(peakIn, std::max(std::fabs(l), std::fabs(r)));
        }
        envIn = std::max(peakIn, envIn * 0.97f);
        processChunk(n, p, midiNotes, numMidiNotes);
        for (int i = 0; i < n; ++i) {
            if (numOut > 1) {
                out[0][done + i] = busL[(size_t) i];
                out[1][done + i] = busR[(size_t) i];
            } else {
                out[0][done + i] = 0.5f * (busL[(size_t) i] + busR[(size_t) i]);
            }
        }
        done += n;
    }
    meterIn.store(gainToDb(envIn));
    meterOut.store(gainToDb(envOut));
    meterGr.store(comp.lastGrDb * gCompWet.current);
    meterDeEss.store(deEsser.lastGrDb * gEqWet.current);
    meterSmooth.store(lissage.lastGrDb);
    meterLeveler.store(leveler.lastGainDb);
    for (int k = 0; k < ResonanceSuppressor::kBands; ++k) meterBands[(size_t) k].store(lissage.bandCutDb(k));
}

void Engine::processChunk(int n, const EngineParams& p, const int* midiNotes, int numMidiNotes) {
    const float fsr = (float) sr;
    const float* mono = monoIn.data();

    if (keyResetPending.exchange(false))
        for (auto& h : keyHist) h.store(0.0f);

    for (int vi = 0; vi < kNumVoices; ++vi) {
        const bool on = p.voices[(size_t) vi].on;
        if (on && !voiceWasOn[(size_t) vi]) { voices[(size_t) vi].reset(); voiceShiftInit[(size_t) vi] = false; }
        voiceTail[(size_t) vi] = on ? latency + 4096 : std::max(0, voiceTail[(size_t) vi] - n);
        voiceWasOn[(size_t) vi] = on;
    }

    // ---- analysis: one pitch mark per period, each one controlled as soon as it exists
    ring.push(mono, n);
    detector.push(mono, n);
    marks.run(ring, detector, [&](int64_t k, const PitchMark& m) { controlMark(k, m, p, midiNotes, numMidiNotes); });

    const int64_t o = ring.written - n - latency; // input time of this chunk's first output sample
    auto ctlOf = [this](int idx) {
        return [this, idx](int64_t k) { return ctl[(size_t) (k & (MarkTracker::kCap - 1))][(size_t) idx]; };
    };

    // ---- lead: pitch correction + voice changer
    const bool needLead = p.correction > 0.001f || std::fabs(p.leadPitch) > 0.001f || std::fabs(p.leadFormant) > 0.001f
                          || std::fabs(p.vibrato - 1.0f) > 0.005f;
    const float procStep = (float) n / (0.03f * fsr);
    const float pm0 = leadProcMix;
    const float pm1 = needLead ? std::min(1.0f, leadProcMix + procStep) : std::max(0.0f, leadProcMix - procStep);
    leadProcMix = pm1;
    if (needLead || pm0 > 0.0f) {
        leadVoice.render(o, n, marks, ring, std::exp2(p.leadFormant / 12.0f), ctlOf(0), leadOut.data());
    } else {
        if (leadVoice.isStarted()) leadVoice.reset();
        std::fill(leadOut.begin(), leadOut.begin() + n, 0.0f);
    }
    // consonants and breaths are passed through untouched (unless the formants are shifted)
    float lv0 = leadVoicedMix, lv1 = lv0;
    {
        bool voicedOut = false;
        const int64_t cnt = marks.size();
        if (cnt > 0) {
            const double t = (double) o + 0.5 * n;
            int64_t k = std::clamp(outHint, marks.oldest(), cnt - 1);
            while (k + 1 < cnt && std::fabs(marks[k + 1].pos - t) <= std::fabs(marks[k].pos - t)) ++k;
            outHint = k;
            voicedOut = marks[k].voiced;
        }
        const float target = (voicedOut || std::fabs(p.leadFormant) > 0.01f) ? 1.0f : 0.0f;
        const float step = (float) n / (0.006f * fsr);
        lv1 = target > lv0 ? std::min(target, lv0 + step) : std::max(target, lv0 - step);
        leadVoicedMix = lv1;
    }

    // ---- harmony voices
    std::fill(busL.begin(), busL.begin() + n, 0.0f);
    std::fill(busR.begin(), busR.begin() + n, 0.0f);
    for (int vi = 0; vi < kNumVoices; ++vi) {
        const VoiceParams& v = p.voices[(size_t) vi];
        if (!v.on && voiceTail[(size_t) vi] <= 0) {
            if (voices[(size_t) vi].isStarted()) voices[(size_t) vi].reset();
            continue;
        }
        voices[(size_t) vi].render(o, n, marks, ring, std::exp2(v.formant / 12.0f), ctlOf(vi + 1), voiceOut.data());

        // timing humanisation + delay
        float tdrift = 0.5f + 0.5f * driftTime[(size_t) vi].advance(n);
        float delayTarget = (v.delayMs + p.humanize * 14.0f * tdrift) * 0.001f * fsr + 2.0f;
        float& ds = voiceDelaySmooth[(size_t) vi];
        if (ds <= 0.0f) ds = delayTarget;

        const float level = dbToGain(v.levelDb);
        const float pan = std::clamp(v.pan, -1.0f, 1.0f);
        const float pl = std::cos((pan + 1.0f) * kPi * 0.25f) * level, pr = std::sin((pan + 1.0f) * kPi * 0.25f) * level;
        auto& dl = voiceDelay[(size_t) vi];
        const float dA = std::exp(-1.0f / (0.08f * fsr));
        for (int i = 0; i < n; ++i) {
            dl.push(voiceOut[(size_t) i]);
            ds = dA * ds + (1.0f - dA) * delayTarget;
            const float y = dl.read(ds);
            busL[(size_t) i] += y * pl;
            busR[(size_t) i] += y * pr;
        }
    }

    // ---- lead / doubles / mix
    const float tight = std::clamp(p.doubleTightness, 0.0f, 1.0f);
    const float baseMs[2] = { 9.0f + 22.0f * (1.0f - tight), 13.0f + 26.0f * (1.0f - tight) };
    const float modRate[2] = { 0.7f, 0.9f };
    float dblTarget[2];
    for (int k = 0; k < 2; ++k) {
        // modulation depth giving roughly `doubleDetune` cents of pitch deviation
        float depth = (std::max(p.doubleDetune, 0.0f) / 1731.0f) * fsr / (kPi * modRate[k]);
        dblTarget[k] = (float) latency + baseMs[k] * 0.001f * fsr + depth * (1.0f + dblMod[(size_t) k].advance(n));
        if (dblDelaySmooth[(size_t) k] <= 0.0f) dblDelaySmooth[(size_t) k] = dblTarget[k];
    }
    const float width = std::clamp(p.doubleWidth, 0.0f, 1.0f);
    const float dPanL[2] = { std::cos((1.0f - width) * kPi * 0.25f), std::cos((1.0f + width) * kPi * 0.25f) };
    const float dPanR[2] = { std::sin((1.0f - width) * kPi * 0.25f), std::sin((1.0f + width) * kPi * 0.25f) };
    const float dsA = std::exp(-1.0f / (0.05f * fsr));

    float peakOut = 0;
    for (int i = 0; i < n; ++i) {
        const float t = (float) (i + 1) / (float) n;
        dryDelayL.push(dryL[(size_t) i]);
        dryDelayR.push(dryR[(size_t) i]);
        monoDelay.push(mono[i]);
        const float dl = dryDelayL.readInt(latency + 1), dr = dryDelayR.readInt(latency + 1);
        const float pm = (pm0 + (pm1 - pm0) * t) * (lv0 + (lv1 - lv0) * t);
        const float lo = leadOut[(size_t) i];
        const float leadL = dl * (1.0f - pm) + lo * pm;
        const float leadR = dr * (1.0f - pm) + lo * pm;
        const float gl = gLead.next();

        float dblL = 0, dblR = 0;
        const float gd = gDouble.next();
        if (gd > 0.0f) {
            for (int k = 0; k < 2; ++k) {
                dblDelaySmooth[(size_t) k] = dsA * dblDelaySmooth[(size_t) k] + (1.0f - dsA) * dblTarget[k];
                const float y = monoDelay.read(dblDelaySmooth[(size_t) k]);
                dblL += y * dPanL[k];
                dblR += y * dPanR[k];
            }
        }
        const float gh = gHarm.next();
        float L = leadL * gl + dblL * gd + busL[(size_t) i] * gh;
        float R = leadR * gl + dblR * gd + busR[(size_t) i] * gh;

        // mixing chain
        // EQ + de-esser (crossfaded by the section switch)
        {
            float wL = eq.process(0, L), wR = eq.process(1, R);
            deEsser.process(wL, wR);
            const float w = gEqWet.next();
            L += (wL - L) * w;
            R += (wR - R) * w;
        }
        // voice smoothing: anti-resonances, then the rider evens the level before the compressor
        lissage.process(L, R);
        leveler.process(L, R);
        {
            const float mk = Compressor::dbToGainFast(p.compMakeupDb);
            float cL = L, cR = R;
            comp.process(cL, cR);
            const float w = gCompWet.next();
            L = L * mk + (cL - L * mk) * w;
            R = R * mk + (cR - R * mk) * w;
        }
        velvet.process(L, R);
        float eL = 0, eR = 0, rL = 0, rR = 0;
        const float ge = gEcho.next(), gr = gRev.next();
        if (ge > 0.0005f || gEcho.isSmoothing()) echo.process(L, R, eL, eR);
        if (gr > 0.0005f || gRev.isSmoothing()) reverb.process(L, R, rL, rR);
        L += eL * ge + rL * gr;
        R += eR * ge + rR * gr;

        const float mx = gMix.next();
        L = dl * (1.0f - mx) + L * mx;
        R = dr * (1.0f - mx) + R * mx;
        const float go = gOut.next();
        L *= go; R *= go;
        limiter.process(L, R);
        busL[(size_t) i] = L;
        busR[(size_t) i] = R;
        peakOut = std::max(peakOut, std::max(std::fabs(L), std::fabs(R)));
    }
    envOut = std::max(peakOut, envOut * 0.97f);
}

} // namespace koravox
