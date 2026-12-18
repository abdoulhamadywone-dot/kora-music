// Koddé e Kossam — vocoder / talkbox ("California Love").
//
// A synthesizer (the carrier) plays the notes: MIDI notes, the note being sung, or a chord on it.
// The voice only lends its MOUTH: the shape of its spectrum (formants), moment by moment.
//   - Talkbox: like Roger Troutman's talk box, the synth goes "through the mouth" — the voice's
//     vocal-tract filter is measured by linear prediction (LPC, 28 poles) every 64 samples and the
//     synth is played through it. Very vocal, very clear words.
//   - Vocodeur: the classic 28-band vocoder — each band of the synth follows the level of the same
//     band in the voice. More "machine" (Daft Punk, Zapp).
// On consonants (s, ch, t) the voice has no pitch: the carrier becomes noise for that moment so
// the words stay readable.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace kossam {

// ------------------------------------------------------------------ carrier synthesizer
class CarrierSynth {
public:
    static constexpr int kVoices = 8;

    void prepare(double sampleRate) { sr = (float) sampleRate; reset(); }
    void reset() {
        for (auto& v : voices) v = Voice {};
        noteCount = 0;
    }

    // notes: fractional MIDI notes to play now (count <= kVoices); glide in ms for a single note
    void setNotes(const float* notes, int count, float glideMs) {
        count = std::clamp(count, 0, kVoices);
        std::array<bool, kVoices> used {};
        // keep the voice already playing a note (no restart, no click), else take a free one
        std::array<int, kVoices> assign; assign.fill(-1);
        for (int i = 0; i < count; ++i)
            for (int v = 0; v < kVoices; ++v)
                if (!used[(size_t) v] && voices[(size_t) v].on && std::fabs(voices[(size_t) v].note - notes[i]) < 0.01f) {
                    used[(size_t) v] = true; assign[(size_t) i] = v; break;
                }
        // a single note moving (legato): glide the voice that played the previous single note
        if (count == 1 && assign[0] < 0 && noteCount == 1)
            for (int v = 0; v < kVoices; ++v)
                if (voices[(size_t) v].on) { used[(size_t) v] = true; assign[0] = v; break; }
        for (int i = 0; i < count; ++i) {
            if (assign[(size_t) i] >= 0) continue;
            for (int v = 0; v < kVoices; ++v)
                if (!used[(size_t) v] && !voices[(size_t) v].on) { used[(size_t) v] = true; assign[(size_t) i] = v; break; }
            if (assign[(size_t) i] < 0)
                for (int v = 0; v < kVoices; ++v)
                    if (!used[(size_t) v]) { used[(size_t) v] = true; assign[(size_t) i] = v; break; }
        }
        const float g = glideMs <= 0.5f ? 0.0f : std::exp(-1.0f / (0.001f * glideMs * sr));
        for (int v = 0; v < kVoices; ++v) {
            Voice& vo = voices[(size_t) v];
            int idx = -1;
            for (int i = 0; i < count; ++i) if (assign[(size_t) i] == v) idx = i;
            if (idx >= 0) {
                if (!vo.on) { vo.cur = notes[idx]; vo.on = true; }
                vo.note = notes[idx];
                vo.glide = count == 1 ? g : 0.0f;
            } else {
                vo.on = false;   // released: its level fades out (no click)
            }
        }
        noteCount = count;
    }

    // notes that follow the voice continuously (slides, vibrato): note i always on voice i, so a
    // moving chord never jumps from one oscillator to another; smoothMs removes the analysis steps
    void setContinuous(const float* notes, int count, float smoothMs) {
        count = std::clamp(count, 0, kVoices);
        const float g = std::exp(-1.0f / (0.001f * std::max(0.5f, smoothMs) * sr));
        for (int v = 0; v < kVoices; ++v) {
            Voice& vo = voices[(size_t) v];
            if (v < count) {
                if (!vo.on) { vo.cur = notes[v]; vo.on = true; }
                vo.note = notes[v];
                vo.glide = g;
            } else {
                vo.on = false;
            }
        }
        noteCount = count;
    }

    // timbre 0..1: saw -> square; detune: cents between the two oscillators of each voice
    inline float next(float timbre, float detuneCents) {
        float sum = 0.0f;
        int active = 0;
        const float det = std::exp2(detuneCents / 1200.0f);
        for (auto& v : voices) {
            const float targetAmp = v.on ? 1.0f : 0.0f;
            v.amp += (targetAmp - v.amp) * 0.0025f;
            if (v.amp < 1.0e-4f && !v.on) continue;
            v.cur = v.glide > 0.0f ? v.glide * v.cur + (1.0f - v.glide) * v.note : v.note;
            const float f = 440.0f * std::exp2((v.cur - 69.0f) / 12.0f);
            const float dt1 = std::min(0.45f, f / sr), dt2 = std::min(0.45f, f * det / sr);
            const float s = osc(v.p1, dt1, timbre) + osc(v.p2, dt2, timbre);
            sum += 0.5f * s * v.amp;
            ++active;
        }
        return active > 0 ? sum / std::sqrt((float) std::max(1, active)) : 0.0f;
    }

    int playing() const { int n = 0; for (auto& v : voices) n += v.on ? 1 : 0; return n; }
    float voiceNote(int i) const { return voices[(size_t) i].on ? voices[(size_t) i].cur : 0.0f; }

private:
    struct Voice { bool on = false; float note = 60, cur = 60, glide = 0, amp = 0, p1 = 0, p2 = 0.37f; };

    static inline float blep(float t, float dt) {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }
    // band-limited saw / square blend (polyBLEP)
    static inline float osc(float& ph, float dt, float timbre) {
        const float saw = 2.0f * ph - 1.0f - blep(ph, dt);
        float ph2 = ph + 0.5f; if (ph2 >= 1.0f) ph2 -= 1.0f;
        const float saw2 = 2.0f * ph2 - 1.0f - blep(ph2, dt);
        const float sq = 0.5f * (saw - saw2);           // pulse, 50 %
        ph += dt; if (ph >= 1.0f) ph -= 1.0f;
        return (1.0f - timbre) * saw + timbre * 1.4f * sq;
    }

    float sr = 48000.0f;
    std::array<Voice, kVoices> voices {};
    int noteCount = 0;
};

// ------------------------------------------------------------------ talkbox: LPC cross-synthesis
class Talkbox {
public:
    static constexpr int kOrder = 28;
    static constexpr int kWin = 1024;

    void prepare(double sampleRate) {
        sr = (float) sampleRate;
        window.resize(kWin);
        for (int i = 0; i < kWin; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos(6.28318530718f * ((float) i + 0.5f) / (float) kWin);
        for (int l = 0; l <= kOrder; ++l) {
            const double a = 2.0 * 3.14159265358979 * 60.0 * l / sr;   // ~60 Hz lag window
            lagWin[(size_t) l] = std::exp(-0.5 * a * a);
        }
        buf.assign(kWin, 0.0f);
        reset();
    }
    void reset() {
        kPrev.fill(0.0f); kCur.fill(0.0f); state.fill(0.0f);
        exPrev = exCur = 0.0f; carrierRms = 1.0e-3f; preZ = 0.0f;
    }

    // analyse the voice around this chunk: `win` = kWin samples centred on the chunk
    void analyse(const float* win) {
        kPrev = kCur;
        exPrev = exCur;
        double energy = 0, wsum = 0;
        for (int i = 0; i < kWin; ++i) {
            const float v = win[i] * window[(size_t) i];
            buf[(size_t) i] = v;
            energy += (double) v * v;
            wsum += (double) window[(size_t) i] * window[(size_t) i];
        }
        if (energy < 1.0e-12) { kCur.fill(0.0f); exCur = 0.0f; return; }
        double r[kOrder + 1];
        for (int l = 0; l <= kOrder; ++l) {
            double s = 0;
            for (int i = l; i < kWin; ++i) s += (double) buf[(size_t) i] * buf[(size_t) (i - l)];
            r[l] = s * lagWin[(size_t) l];
        }
        r[0] *= 1.0003;
        r[0] += 1.0e-12;
        double a[kOrder + 1] = { 1.0 }, tmp[kOrder + 1];
        double err = r[0];
        int i = 1;
        for (; i <= kOrder; ++i) {
            double acc = r[i];
            for (int m = 1; m < i; ++m) acc += a[m] * r[i - m];
            double ki = std::clamp(-acc / err, -0.995, 0.995);
            for (int m = 1; m < i; ++m) tmp[m] = a[m] + ki * a[i - m];
            for (int m = 1; m < i; ++m) a[m] = tmp[m];
            a[i] = ki;
            err *= (1.0 - ki * ki);
            kCur[(size_t) (i - 1)] = (float) ki;
            if (err <= 1.0e-15) break;
        }
        for (int m = i; m < kOrder; ++m) kCur[(size_t) m] = 0.0f;
        // RMS of the excitation (prediction error) per sample of the unwindowed voice
        exCur = (float) std::sqrt(std::max(0.0, err) / std::max(1.0e-9, wsum));
    }

    // one output sample: carrier (already playing the notes), noise for consonants, frac = position
    // in the chunk (0..1) to glide the filter from the previous analysis to this one
    inline float process(float carrier, float noise, float voicedness, float frac) {
        // whiten the carrier (a saw falls 6 dB / octave) and normalise it
        const float w = carrier - 0.95f * preZ;
        preZ = carrier;
        carrierRms = 0.9995f * carrierRms + 0.0005f * w * w;
        const float c = w / std::sqrt(carrierRms + 1.0e-9f);
        const float ex = (exPrev + (exCur - exPrev) * frac);
        const float e = ex * (voicedness * c + (1.0f - voicedness) * noise);
        // vocal-tract filter (lattice, always stable)
        float k[kOrder];
        for (int m = 0; m < kOrder; ++m) k[m] = kPrev[(size_t) m] + (kCur[(size_t) m] - kPrev[(size_t) m]) * frac;
        float f = e;
        for (int m = kOrder; m >= 1; --m) {
            f -= k[m - 1] * state[(size_t) (m - 1)];
            if (m < kOrder) state[(size_t) m] = state[(size_t) (m - 1)] + k[m - 1] * f;
        }
        state[0] = f;
        if (!std::isfinite(f)) { state.fill(0.0f); return 0.0f; }
        return f;
    }

private:
    float sr = 48000.0f;
    std::vector<float> window, buf;
    std::array<double, kOrder + 1> lagWin {};
    std::array<float, kOrder> kPrev {}, kCur {}, state {};
    float exPrev = 0, exCur = 0, carrierRms = 1.0e-3f, preZ = 0;
};

// ------------------------------------------------------------------ classic band vocoder
class BandVocoder {
public:
    static constexpr int kBands = 28;

    void prepare(double sampleRate) {
        sr = (float) sampleRate;
        const float lo = 90.0f, hi = std::min(11000.0f, 0.45f * sr);
        for (int b = 0; b < kBands; ++b) {
            const float f = lo * std::pow(hi / lo, (float) b / (float) (kBands - 1));
            const float q = 7.0f;
            for (auto* bq : { &anaA[(size_t) b], &anaB[(size_t) b], &synA[(size_t) b], &synB[(size_t) b] }) bq->set(f, q, sr);
            // brighter bands react faster (consonants)
            const float atk = 2.0f, rel = std::clamp(40.0f - 12.0f * std::log2(f / 200.0f), 12.0f, 45.0f);
            aAtk[(size_t) b] = std::exp(-1.0f / (0.001f * atk * sr));
            aRel[(size_t) b] = std::exp(-1.0f / (0.001f * rel * sr));
        }
        cRel = std::exp(-1.0f / (0.001f * 60.0f * sr));
        reset();
    }
    void reset() {
        for (auto* arr : { &anaA, &anaB, &synA, &synB }) for (auto& bq : *arr) bq.reset();
        env.fill(0.0f);
        cenv.fill(0.0f);
        preZ = 0.0f;
    }

    inline float process(float voice, float carrier, float noise, float voicedness) {
        const float w = carrier - 0.9f * preZ;      // brighter carrier: the high bands have something to play
        preZ = carrier;
        const float exc = voicedness * w + (1.0f - voicedness) * 2.0f * noise;
        float out = 0.0f;
        for (int b = 0; b < kBands; ++b) {
            const float vb = anaB[(size_t) b].process(anaA[(size_t) b].process(voice));
            const float a = std::fabs(vb);
            float& e = env[(size_t) b];
            e = a > e ? aAtk[(size_t) b] * e + (1 - aAtk[(size_t) b]) * a : aRel[(size_t) b] * e + (1 - aRel[(size_t) b]) * a;
            const float cb = synB[(size_t) b].process(synA[(size_t) b].process(exc));
            // normalised: each band of the synth is brought to the level of the same band of the voice
            float& ce = cenv[(size_t) b];
            const float ac = std::fabs(cb);
            ce = ac > ce ? aAtk[(size_t) b] * ce + (1 - aAtk[(size_t) b]) * ac : cRel * ce + (1 - cRel) * ac;
            out += cb * e / (ce + 1.0e-4f);
        }
        return out * 1.3f;
    }

private:
    // constant-peak band-pass (RBJ), 2nd order
    struct BP {
        float b0 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void set(float f, float q, float sr) {
            const float w = 6.28318530718f * f / sr, alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
            b0 = alpha / a0; b2 = -alpha / a0; a1 = -2.0f * std::cos(w) / a0; a2 = (1.0f - alpha) / a0;
        }
        void reset() { z1 = z2 = 0; }
        inline float process(float x) {
            const float y = b0 * x + z1;
            z1 = -a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    float sr = 48000.0f;
    std::array<BP, kBands> anaA {}, anaB {}, synA {}, synB {};
    std::array<float, kBands> env {}, cenv {}, aAtk {}, aRel {};
    float cRel = 0.0f;
    float preZ = 0.0f;
};

} // namespace kossam
