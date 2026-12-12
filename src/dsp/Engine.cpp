// KoraVox — vocal harmonizer / doubler / pitch-correction engine
#include "Engine.h"
#include <cmath>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wfloat-conversion"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace koravox {

// ---------------------------------------------------------------------------------------------
// High-quality spectral pitch shifter (Signalsmith Stretch) with formant preservation.
class VoiceShifter {
public:
    // 120 ms analysis blocks (best quality for voices, down to ~70 Hz). The interval sets how
    // often the pitch map is updated: harmonies use 30 ms, the pitch-corrected lead uses 10 ms
    // so fast "hard tune" settings can follow (and flatten) vibrato. Latency is identical.
    void prepare(double sampleRate, double intervalSeconds) {
        sr = (float) sampleRate;
        stretch.configure(1, (int) (sampleRate * 0.12), (int) (sampleRate * intervalSeconds));
        reset();
    }
    void reset() {
        stretch.reset();
        stretch.setTransposeSemitones(0);
        stretch.setFormantSemitones(0, true);
    }
    int inputLatency() const { return stretch.inputLatency(); }
    int outputLatency() const { return stretch.outputLatency(); }

    void set(float shiftSemis, float formantSemis, float f0Hz) {
        stretch.setTransposeSemitones(shiftSemis);
        stretch.setFormantSemitones(formantSemis, true); // keep the vocal formants in place
        // Always give the formant analysis a valid fundamental: the library's own estimate
        // returns 0 on silence, which leads to a division by zero inside the formant envelope.
        float base = (f0Hz > 40.0f && f0Hz < 2000.0f) ? f0Hz : 200.0f;
        stretch.setFormantBase(base / sr);
    }
    // Returns false (and outputs silence) if the shifter produced non-finite samples;
    // the shifter is then reset so a numerical problem can never turn into noise.
    bool process(const float* in, float* out, int n) {
        const float* ins[1] = { in };
        float* outs[1] = { out };
        stretch.process(ins, n, outs, n);
        bool ok = true;
        for (int i = 0; i < n; ++i) if (!std::isfinite(out[i]) || std::fabs(out[i]) > 64.0f) { ok = false; break; }
        if (!ok) {
            std::fill(out, out + n, 0.0f);
            stretch.reset();
        }
        return ok;
    }
private:
    float sr = 48000;
    signalsmith::stretch::SignalsmithStretch<float> stretch{ 0x4b6f7261L };
};

// ---------------------------------------------------------------------------------------------
Engine::Engine() {
    lead = std::make_unique<VoiceShifter>();
    for (auto& v : voices) v = std::make_unique<VoiceShifter>();
    for (auto& t : voiceTargets) t.store(0.0f);
}
Engine::~Engine() = default;

void Engine::prepare(double sampleRate, int maxBlockSize) {
    sr = sampleRate;
    maxBlock = std::max(1, maxBlockSize);
    const float fsr = (float) sr;

    detector.prepare(sr);
    lead->prepare(sr, 0.01);
    for (auto& v : voices) v->prepare(sr, 0.03);
    inLat = lead->inputLatency();
    latency = lead->inputLatency() + lead->outputLatency();

    const size_t n = (size_t) maxBlock;
    for (auto* b : { &monoIn, &dryL, &dryR, &leadOut, &voiceOut, &busL, &busR, &tmp }) b->assign(n, 0.0f);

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
    for (auto* s : { &gLead, &gDouble, &gHarm, &gIn, &gOut, &gMix }) s->setRampLength(ramp);

    eq.reset();
    deEsser.prepare(fsr);
    comp.prepare(fsr);
    echo.prepare(fsr);
    reverb.prepare(fsr);
    limiter.prepare(fsr);
    lastRevSize = lastRevDamp = -1;
    reset();
}

void Engine::reset() {
    detector.reset();
    lead->reset();
    for (auto& v : voices) v->reset();
    dryDelayL.clear(); dryDelayR.clear(); monoDelay.clear();
    for (auto& d : voiceDelay) d.clear();
    leadQuant.reset(); harmQuant.reset(); chromQuant.reset();
    leadCorrSmooth = 0;
    voiceShiftSmooth.fill(0); voiceShiftInit.fill(false);
    voiceGain.fill(0); voiceDelaySmooth.fill(0); voiceWasOn.fill(false);
    dblDelaySmooth.fill(0);
    gateGain = 1; leadProcMix = 0; hasPitch = false; lastF0 = 0;
    gLead.reset(1); gDouble.reset(0); gHarm.reset(1); gIn.reset(1); gOut.reset(1); gMix.reset(1);
    eq.reset(); deEsser.reset(); comp.reset(); echo.reset(); reverb.reset(); limiter.reset();
    envIn = envOut = 0;
    time = 0;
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
    comp.enabled = p.compOn; comp.threshDb = p.compThreshDb; comp.ratio = p.compRatio;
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
        int n = std::min({ 64, numSamples - done, maxBlock });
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
        processChunk(0, n, p, midiNotes, numMidiNotes);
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
    meterGr.store(comp.lastGrDb);
    meterDeEss.store(deEsser.lastGrDb);
}

void Engine::processChunk(int, int n, const EngineParams& p, const int* midiNotes, int numMidiNotes) {
    const float fsr = (float) sr;
    const float* mono = monoIn.data();

    // ---- pitch analysis, aligned with the stretcher's processing time
    detector.push(mono, n);
    const int64_t procTime = time + n - inLat;
    const PitchFrame fr = detector.frameAt(procTime);
    float m = fr.midi;
    if (fr.voiced) { hasPitch = true; lastF0 = fr.f0; }
    detectedMidi.store(fr.voiced ? fr.midi : 0.0f);
    detectedVoiced.store(fr.voiced);

    const uint16_t keyMask = transposeMask(scaleMask(p.scale), p.key);
    int nScale = -1000, nChrom = -1000;
    if (hasPitch && m > 0) {
        if (fr.voiced) {
            nScale = harmQuant.process(m, keyMask);
            nChrom = chromQuant.process(m, 0xFFF);
        } else {
            nScale = harmQuant.current; nChrom = chromQuant.current;
        }
    }

    // ---- lead: pitch correction + voice changer
    if (fr.voiced) {
        int target = leadQuant.process(m, keyMask);
        float corr = std::clamp((float) target - m, -1.0f, 1.0f);
        float a = p.retuneMs <= 0.5f ? 0.0f : std::exp(-(float) n / (0.001f * p.retuneMs * fsr));
        leadCorrSmooth = a * leadCorrSmooth + (1.0f - a) * corr;
        correctedMidi.store(m + p.correction * leadCorrSmooth);
    } else {
        correctedMidi.store(0.0f);
    }
    const bool needLead = p.correction > 0.001f || std::fabs(p.leadPitch) > 0.001f || std::fabs(p.leadFormant) > 0.001f;
    lead->set(p.leadPitch + p.correction * leadCorrSmooth, p.leadFormant, lastF0);
    lead->process(mono, leadOut.data(), n);

    // ---- harmony voices
    std::fill(busL.begin(), busL.begin() + n, 0.0f);
    std::fill(busR.begin(), busR.begin() + n, 0.0f);
    const float glideA = std::exp(-(float) n / (0.001f * std::max(p.glideMs, 3.0f) * fsr));
    const float voiceRamp = (float) n / (0.02f * fsr);
    for (int vi = 0; vi < kNumVoices; ++vi) {
        const VoiceParams& v = p.voices[(size_t) vi];
        auto& shifter = *voices[(size_t) vi];
        float shift = 0;
        bool active = v.on && computeHarmonyShift(p, vi, m, nScale, nChrom, midiNotes, numMidiNotes, shift);
        if (v.on && !voiceWasOn[(size_t) vi]) { shifter.reset(); voiceShiftInit[(size_t) vi] = false; }
        voiceWasOn[(size_t) vi] = v.on;

        float& g = voiceGain[(size_t) vi];
        float gTarget = active ? 1.0f : 0.0f;
        if (!v.on && g <= 0.0f) { voiceTargets[(size_t) vi].store(0.0f); continue; }

        if (active) {
            if (!voiceShiftInit[(size_t) vi]) { voiceShiftSmooth[(size_t) vi] = shift; voiceShiftInit[(size_t) vi] = true; }
            voiceShiftSmooth[(size_t) vi] = glideA * voiceShiftSmooth[(size_t) vi] + (1.0f - glideA) * shift;
        }
        float drift = driftPitch[(size_t) vi].advance(n) * p.humanize * 10.0f; // cents
        float totalShift = voiceShiftSmooth[(size_t) vi] + (v.detuneCents + drift) * 0.01f;
        voiceTargets[(size_t) vi].store(active && hasPitch ? m + voiceShiftSmooth[(size_t) vi] : 0.0f);

        shifter.set(totalShift, v.formant, lastF0);
        shifter.process(mono, voiceOut.data(), n);

        // timing humanisation + delay
        float tdrift = 0.5f + 0.5f * driftTime[(size_t) vi].advance(n);
        float delayTarget = (v.delayMs + p.humanize * 14.0f * tdrift) * 0.001f * fsr + 2.0f;
        float& ds = voiceDelaySmooth[(size_t) vi];
        if (ds <= 0.0f) ds = delayTarget;

        float level = dbToGain(v.levelDb);
        float pan = std::clamp(v.pan, -1.0f, 1.0f);
        float pl = std::cos((pan + 1.0f) * kPi * 0.25f), pr = std::sin((pan + 1.0f) * kPi * 0.25f);
        float g0 = g;
        float g1 = gTarget > g ? std::min(1.0f, g + voiceRamp) : std::max(0.0f, g - voiceRamp);
        auto& dl = voiceDelay[(size_t) vi];
        const float dA = std::exp(-1.0f / (0.08f * fsr));
        for (int i = 0; i < n; ++i) {
            dl.push(voiceOut[(size_t) i]);
            ds = dA * ds + (1.0f - dA) * delayTarget;
            float y = dl.read(ds);
            float gg = (g0 + (g1 - g0) * ((float) (i + 1) / (float) n)) * level;
            busL[(size_t) i] += y * gg * pl;
            busR[(size_t) i] += y * gg * pr;
        }
        g = g1;
    }

    // ---- sibilance gate for the harmonies (decided at output time)
    const PitchFrame fo = detector.frameAt(time + n / 2 - latency);
    float gateTarget = (fo.sibilant || (!fo.voiced && fo.rmsDb > -50.0f)) ? 1.0f - p.sibilanceGate : 1.0f;
    float gateA = std::exp(-(float) n / (0.001f * (gateTarget < gateGain ? 4.0f : 25.0f) * fsr));
    float gate0 = gateGain;
    gateGain = gateA * gateGain + (1.0f - gateA) * gateTarget;

    // ---- lead / doubles / mix
    const float procTarget = needLead ? 1.0f : 0.0f;
    const float procStep = (float) n / (0.03f * fsr);
    float pm0 = leadProcMix;
    float pm1 = procTarget > leadProcMix ? std::min(1.0f, leadProcMix + procStep) : std::max(0.0f, leadProcMix - procStep);
    leadProcMix = pm1;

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
    float grMax = 0;
    for (int i = 0; i < n; ++i) {
        float t = (float) (i + 1) / (float) n;
        dryDelayL.push(dryL[(size_t) i]);
        dryDelayR.push(dryR[(size_t) i]);
        monoDelay.push(mono[i]);
        float dl = dryDelayL.readInt(latency), dr = dryDelayR.readInt(latency);
        float pm = pm0 + (pm1 - pm0) * t;
        float lo = leadOut[(size_t) i];
        float leadL = dl * (1.0f - pm) + lo * pm;
        float leadR = dr * (1.0f - pm) + lo * pm;
        float gl = gLead.next();

        float dblL = 0, dblR = 0;
        float gd = gDouble.next();
        if (gd > 0.0f) {
            for (int k = 0; k < 2; ++k) {
                dblDelaySmooth[(size_t) k] = dsA * dblDelaySmooth[(size_t) k] + (1.0f - dsA) * dblTarget[k];
                float y = monoDelay.read(dblDelaySmooth[(size_t) k]);
                dblL += y * dPanL[k];
                dblR += y * dPanR[k];
            }
        }
        float gh = gHarm.next() * (gate0 + (gateGain - gate0) * t);
        float L = leadL * gl + dblL * gd + busL[(size_t) i] * gh;
        float R = leadR * gl + dblR * gd + busR[(size_t) i] * gh;

        // mixing chain
        L = eq.process(0, L);
        R = eq.process(1, R);
        deEsser.process(L, R);
        comp.process(L, R);
        grMax = std::min(grMax, comp.lastGrDb);
        float eL = 0, eR = 0, rL = 0, rR = 0;
        if (p.echoMix > 0.0005f) echo.process(L, R, eL, eR);
        if (p.reverbMix > 0.0005f) reverb.process(L, R, rL, rR);
        L += eL * p.echoMix + rL * p.reverbMix;
        R += eR * p.echoMix + rR * p.reverbMix;

        float mx = gMix.next();
        L = dl * (1.0f - mx) + L * mx;
        R = dr * (1.0f - mx) + R * mx;
        float go = gOut.next();
        L *= go; R *= go;
        limiter.process(L, R);
        busL[(size_t) i] = L;
        busR[(size_t) i] = R;
        peakOut = std::max(peakOut, std::max(std::fabs(L), std::fabs(R)));
    }
    envOut = std::max(peakOut, envOut * 0.97f);
    time += n;
}

} // namespace koravox
