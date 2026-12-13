// Diagnostic Musique Denoise — mains hum remover (50/60 Hz and harmonics).
//
// Each harmonic is removed by a very narrow notch (4 Hz wide) built from a second-order
// allpass: notch = (x + A(x)) / 2, so the part taken away, r = (x - A(x)) / 2, is a pure narrow
// band around the hum frequency. Runs in double precision because the poles sit extremely
// close to the unit circle.
//
// A voice whose note falls on a hum harmonic (a fundamental near 100, 150, 200, 250... Hz,
// or one of its overtones) must not be notched. Each notch therefore watches its own narrow
// band: the hum is steady, so the floor of that band's power over the last 4 s is the hum.
// When the band carries much more than that floor, a voice is singing there: the notch opens
// up in proportion (the hum is masked by the voice at that very frequency anyway) and closes
// again as soon as the voice leaves. In the silences, the notches are fully in.
#pragma once
#include <cstddef>
#include <algorithm>
#include <cmath>

namespace dmd {

class HumFilter {
public:
    static constexpr int kMaxHarmonics = 8;

    void prepare(double sampleRate) {
        sr = sampleRate; f0 = 0; nsec = 0;
        pwCoef = 1.0 - std::exp(-1.0 / (0.03 * sr));
        downCoef = 1.0 - std::exp(-1.0 / (0.005 * sr));   // a voice arrives: open fast
        upCoef = 1.0 - std::exp(-1.0 / (0.06 * sr));      // it leaves: close more gently
        subLen = (int) std::lround(0.5 * sr / kUpdate);
        warmLen = (int) std::lround(0.3 * sr / kUpdate);
        reset();
    }

    void reset() {
        for (auto& s : sec) {
            s.x1 = s.x2 = s.y1 = s.y2 = 0;
            s.pw = 0; s.dep = 1; s.tgt = 1; s.cur = kBig;
            for (double& m : s.mins) m = kBig;
        }
        tick = 0; sub = 0; subPos = 0; warm = warmLen;
    }

    void setFundamental(double hz) {
        if (nsec > 0 && std::fabs(hz - f0) < 1.0e-9) return;
        f0 = hz;
        nsec = 0;
        constexpr double bw = 4.0;
        const double t = std::tan(3.14159265358979323846 * bw / sr);
        const double a2 = (1.0 - t) / (1.0 + t);
        for (int h = 1; h <= kMaxHarmonics; ++h) {
            const double f = hz * h;
            if (f > 1000.0 || f > 0.45 * sr) break;
            Sec& s = sec[nsec++];
            s.a2 = a2;
            s.b1 = -std::cos(2.0 * 3.14159265358979323846 * f / sr) * (1.0 + a2);
        }
        reset();
    }

    // depth 0 = untouched, 1 = full notches (each one still opens under a voice)
    float process(float in, float depth) {
        double x = in;
        for (int i = 0; i < nsec; ++i) {
            Sec& s = sec[i];
            const double ap = s.a2 * x + s.b1 * s.x1 + s.x2 - s.b1 * s.y1 - s.a2 * s.y2;
            s.x2 = s.x1; s.x1 = x;
            s.y2 = s.y1; s.y1 = ap;
            const double r = 0.5 * (x - ap);
            s.pw += pwCoef * (r * r - s.pw);
            s.dep += (s.tgt < s.dep ? downCoef : upCoef) * (s.tgt - s.dep);
            x -= depth * s.dep * r;
        }
        if (++tick == kUpdate) { tick = 0; update(); }
        return (float) x;
    }

    // how far each notch is in right now (0..1), for tests and metering
    float notchDepth(int harmonic) const { return harmonic < nsec ? (float) sec[harmonic].dep : 0.0f; }

private:
    static constexpr int kUpdate = 64, kSubs = 8;
    static constexpr double kBig = 1.0e30, kSilent = 1.0e-14, kBias = 2.0;

    struct Sec {
        double a2 = 0, b1 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double pw = 0, dep = 1, tgt = 1, cur = kBig;
        double mins[kSubs] = {};
    };

    void update() {
        // digital silence (the start of a take, an edit, the look-ahead filling up): the floors
        // are learnt again once sound is back, after a short warm-up
        bool silent = true;
        for (int i = 0; i < nsec; ++i) silent = silent && sec[i].pw <= kSilent;
        if (silent && nsec > 0) {
            warm = warmLen;
            for (auto& s : sec) { s.cur = kBig; for (double& m : s.mins) m = kBig; }
            return;
        }
        if (warm > 0) { --warm; return; }   // the band powers are still building up: notches in
        const bool roll = ++subPos >= subLen;
        if (roll) { subPos = 0; sub = (sub + 1) % kSubs; }
        for (int i = 0; i < nsec; ++i) {
            Sec& s = sec[i];
            if (s.pw > kSilent) s.cur = std::min(s.cur, s.pw);
            double floor = s.cur;
            for (double m : s.mins) floor = std::min(floor, m);
            s.tgt = floor >= kBig || s.pw <= kSilent ? 1.0 : std::min(1.0, kBias * floor / s.pw);
            if (roll) { s.mins[sub] = s.cur; s.cur = kBig; }
        }
    }

    Sec sec[kMaxHarmonics];
    int nsec = 0;
    double sr = 48000, f0 = 0, pwCoef = 0, downCoef = 0, upCoef = 0;
    int tick = 0, sub = 0, subPos = 0, subLen = 1, warm = 0, warmLen = 1;
};

} // namespace dmd
