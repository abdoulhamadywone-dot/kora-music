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
    for (auto& t : tones) t.prepare((int) std::ceil(4.0f * tMax) + 512);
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
    // crowd: each singer a little late (8-45 ms) and wandering slowly
    for (int t = 0; t < kTones; ++t) {
        toneDelay[(size_t) t].prepare((int) (0.08 * sr));
        for (int s = 0; s < kMaxSingers / kTones; ++s) {
            const int id = t * (kMaxSingers / kTones) + s;
            auto& m = singerMod[(size_t) t][(size_t) s];
            m.seed(911u + (unsigned) id * 131u);
            m.setRate(0.25f + 0.045f * (float) ((id * 7) % 11), fsr);
            singerBase[(size_t) t][(size_t) s] = 0.008f + 0.037f * (float) ((id * 37) % 29) / 28.0f;
            // pans spread evenly, interleaved between the chord tones
            const float u = ((float) ((id * 13) % kMaxSingers) + 0.5f) / (float) kMaxSingers;
            singerPan[(size_t) t][(size_t) s] = 2.0f * u - 1.0f;
            singerGain[(size_t) t][(size_t) s] = 0.7f + 0.3f * (float) ((id * 53) % 17) / 16.0f;
        }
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
    for (auto& t : tones) t.reset();
    for (auto& c : ctl) c = {};
    dryDelayL.clear(); dryDelayR.clear();
    amFollow.reset();
    std::fill(amRing.begin(), amRing.end(), 0.0f);
    flatPrev = 0.0f;
    outHint = 0;
    lastVoicedMidi = lastBentMidi = 0.0f;
    for (auto& d : toneDelay) d.clear();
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

// intervals (semitones) of the chord tones on `note`; returns how many tones are distinct voices
int Engine::chordIntervals(ChoirChord c, float note, const EngineParams& p, int* iv) const {
    switch (c) {
        case ChoirChord::Unison:  iv[0] = 0; iv[1] = 0; iv[2] = 0; iv[3] = 0; break;
        case ChoirChord::Octaves: iv[0] = 0; iv[1] = 12; iv[2] = -12; iv[3] = 0; break;
        case ChoirChord::Fifth:   iv[0] = 0; iv[1] = 7; iv[2] = -5; iv[3] = 12; break;
        case ChoirChord::Major:   iv[0] = 0; iv[1] = 4; iv[2] = 7; iv[3] = 12; break;
        case ChoirChord::Minor:   iv[0] = 0; iv[1] = 3; iv[2] = 7; iv[3] = 12; break;
        case ChoirChord::Sus4:    iv[0] = 0; iv[1] = 5; iv[2] = 7; iv[3] = 12; break;
        case ChoirChord::Seventh: iv[0] = 0; iv[1] = 4; iv[2] = 7; iv[3] = 10; break;
        case ChoirChord::Scale: default: {
            // a third and a fifth inside the key and scale, on the sung note, plus the octave
            const uint16_t mask = transposeMask(scaleMask((Scale) std::clamp(p.scale, 0, (int) Scale::Count - 1)), p.key);
            const int n = nearestInMask(note, mask);
            iv[0] = 0;
            iv[1] = stepInMask(n, 2, mask) - n;
            iv[2] = stepInMask(n, 4, mask) - n;
            iv[3] = 12;
            break;
        }
    }
    return kTones;
}

// ------------------------------------------------------------------ per pitch mark
void Engine::controlMark(int64_t k, const PitchMark& m, const EngineParams& p) {
    auto& c = ctl[(size_t) (k & (MarkTracker::kCap - 1))];
    const int64_t t = (int64_t) m.pos;
    float shift = std::clamp(p.pitch + 12.0f * modSum(ModTarget::Pitch, t, m.voiced ? m.midi : 0.0f, p), -24.0f, 24.0f);
    float bent = 0.0f;
    if (m.voiced && m.midi > 0.0f) {
        if (p.flatten) {
            // the whole voice on one note (the pitch knob and the modulations still move it)
            const float target = p.flattenNote;
            flatPrev = flatPrev <= 0.0f ? target : flatPrev + (target - flatPrev) * 0.5f;
            shift += flatPrev - m.midi;
        } else {
            flatPrev = 0.0f;
        }
        bent = m.midi + shift;
    }
    c[0] = { shift, 1.0f };
    // crowd tones on the bent note
    int iv[kTones];
    chordIntervals(p.choirChord, bent > 0.0f ? bent : 60.0f, p, iv);
    static const float detune[kTones] = { 0.0f, 0.09f, -0.11f, 0.06f };   // semitones, the people are not perfect
    for (int j = 0; j < kTones; ++j) {
        const float h = p.choirHuman;
        c[(size_t) (1 + j)] = { std::clamp(shift + (float) iv[j] + detune[j] * h, -36.0f, 36.0f), 1.0f };
        if (m.voiced) choirNotes[j].store(bent > 0.0f ? (float) std::lround(bent) + (float) iv[j] : 0.0f, std::memory_order_relaxed);
    }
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

    // ---- crowd
    const float cTarget = p.choirOn ? 1.0f : 0.0f;
    const float c0 = choirMix;
    choirMix += (cTarget - choirMix) * std::min(1.0f, (float) n / (0.03f * fsr));
    if (p.choirOn || c0 > 1.0e-4f) {
        const int singersPerTone = std::clamp(p.choirSingers, 4, kMaxSingers) / kTones;
        const float norm = 1.0f / std::sqrt((float) (singersPerTone * kTones));
        static const float toneFormant[kTones] = { 0.0f, 0.7f, -0.8f, 0.35f };
        const float cg = dbToGain(p.choirDb + choirModDb) / dbToGain(p.choirDb);
        std::array<float, 64> cl {}, cr {};
        for (int j = 0; j < kTones; ++j) {
            const float fj = std::clamp(formantSt + toneFormant[j] * p.choirHuman * 1.5f, -12.0f, 12.0f);
            tones[(size_t) j].render(o, n, marks, ring, std::exp2(fj / 12.0f), ctlOf(1 + j), toneOut.data());
            auto& dl = toneDelay[(size_t) j];
            for (int i = 0; i < n; ++i) dl.push(toneOut[(size_t) i]);
            for (int s = 0; s < singersPerTone; ++s) {
                auto& mod = singerMod[(size_t) j][(size_t) s];
                const float w = mod.advance(n);                       // -1..1, slow
                const float base = singerBase[(size_t) j][(size_t) s] * (0.35f + 0.65f * p.choirHuman);
                const float dSamples = (0.004f + base + 0.0025f * p.choirHuman * w) * fsr;
                const float pan = singerPan[(size_t) j][(size_t) s] * p.choirWidth;
                const float gl = std::sqrt(0.5f * (1.0f - pan)), gr = std::sqrt(0.5f * (1.0f + pan));
                const float g = singerGain[(size_t) j][(size_t) s] * norm;
                for (int i = 0; i < n; ++i) {
                    // read back in the delay line: older for the earlier samples of the chunk
                    const float v = dl.read(dSamples + (float) (n - i)) * g;
                    cl[(size_t) i] += v * gl;
                    cr[(size_t) i] += v * gr;
                }
            }
        }
        const float lpHz = 12000.0f - 7000.0f * p.choirDistance;
        crowdLp[0].set(Biquad::LowPass, lpHz, 0.7f, 0, fsr);
        crowdLp[1].set(Biquad::LowPass, lpHz, 0.7f, 0, fsr);
        for (int i = 0; i < n; ++i) {
            const float a = c0 + (choirMix - c0) * (float) (i + 1) / (float) n;
            float l = crowdLp[0].process(cl[(size_t) i]), r = crowdLp[1].process(cr[(size_t) i]);
            float rl = 0, rr = 0;
            room.process(l, r, rl, rr);
            const float wet = p.choirDistance;
            const float g = gChoir.next() * cg * a * 1.4f;
            busL[(size_t) i] += (l * (1.0f - 0.5f * wet) + rl * wet * 1.2f) * g;
            busR[(size_t) i] += (r * (1.0f - 0.5f * wet) + rr * wet * 1.2f) * g;
        }
    } else {
        for (auto& t : tones) if (t.isStarted()) t.reset();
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
            // the note being sung (after Hauteur / Flatten), on the key's notes
            const uint16_t mask = transposeMask(scaleMask((Scale) std::clamp(p.scale, 0, (int) Scale::Count - 1)), p.key);
            const float root = (float) nearestInMask(lastBentMidi, mask) + (float) oct;
            notes[count++] = root;
            if (p.vocSource == VocSource::Chord) {
                int iv[kTones];
                chordIntervals(p.vocChord == ChoirChord::Unison ? ChoirChord::Major : p.vocChord, root, p, iv);
                for (int j = 1; j < kTones && count < CarrierSynth::kVoices; ++j)
                    if (iv[j] != 0 && iv[j] != 12) notes[count++] = root + (float) iv[j];
                notes[count++] = root - 12.0f;                 // a bass under the chord
            }
        }
        synth.setNotes(notes, count, p.vocGlideMs);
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
