// Diagnostic Musique Denoise — stationary noise spectrum tracker (see NoiseTracker.h)
#include "NoiseTracker.h"
#include <algorithm>
#include <cmath>

namespace dmd {

// Ratio between the mean noise power and the minimum of its smoothed periodogram over the
// search window (calibrated on white and pink noise by tests/DenoiseTest.cpp).
static constexpr float kBias = 2.0f;

void NoiseTracker::prepare(int bins, double fps) {
    nb = bins;
    const double hop = 1.0 / fps;
    aS = (float) std::exp(-hop / 0.035);
    aD = (float) std::exp(-hop / 0.25);
    fall = (float) (1.0 - std::exp(-hop / 0.05));
    aP = (float) std::exp(-hop / 0.03);
    rise = (float) (1.0 - std::exp(-hop / 1.0));
    V = std::max(4, (int) std::lround(2.4 / U / hop));
    settleFrames = (long long) std::lround(1.5 / hop);
    for (auto* v : { &S, &cmin, &ringMin, &rec, &pr, &out, &profile }) v->assign((size_t) nb, 0.0f);
    ring.assign((size_t) (nb * U), 0.0f);
    profileValid = false;
    reset();
}

void NoiseTracker::reset() {
    n = 0;
    sub = 0;
    slot = 0;
    std::fill(pr.begin(), pr.end(), 0.0f);
    if (profileValid) {
        std::copy(profile.begin(), profile.end(), out.begin());
        std::copy(profile.begin(), profile.end(), rec.begin());
    } else {
        std::fill(out.begin(), out.end(), 0.0f);
        std::fill(rec.begin(), rec.end(), 0.0f);
    }
}

void NoiseTracker::setProfile(const float* p) {
    if (p == nullptr) { profileValid = false; return; }
    std::copy(p, p + nb, profile.begin());
    const bool first = ! profileValid;
    profileValid = true;
    if (first && n < 8) reset();
}

void NoiseTracker::update(const float* P, bool digitalSilence) {
    if (digitalSilence) return;
    const bool first = n == 0;
    for (int k = 0; k < nb; ++k) {
        const float l = P[std::max(0, k - 1)], c = P[k], r = P[std::min(nb - 1, k + 1)];
        const float pf = 0.25f * l + 0.5f * c + 0.25f * r;
        if (first) {
            S[(size_t) k] = cmin[(size_t) k] = ringMin[(size_t) k] = pf;
            for (int u = 0; u < U; ++u) ring[(size_t) (u * nb + k)] = pf;
            if (! profileValid) rec[(size_t) k] = c;
        }
        float& s = S[(size_t) k];
        s = aS * s + (1.0f - aS) * pf;
        float& cm = cmin[(size_t) k];
        cm = std::min(cm, s);
        const float floorEst = kBias * std::min(ringMin[(size_t) k], cm);
        // presence of something above the steady floor in this bin
        const float present = s > 5.0f * floorEst ? 1.0f : 0.0f;
        float& p = pr[(size_t) k];
        p = aP * p + (1.0f - aP) * present;
        const float ad = aD + (1.0f - aD) * p;
        float& rc = rec[(size_t) k];
        rc = ad * rc + (1.0f - ad) * c;
        float target = std::min(rc, 2.0f * floorEst);
        if (profileValid) target = std::min(target, 4.0f * profile[(size_t) k]);
        float& o = out[(size_t) k];
        o += (target < o ? fall : rise) * (target - o);
    }
    if (++sub >= V) {
        sub = 0;
        std::copy(cmin.begin(), cmin.end(), ring.begin() + (ptrdiff_t) (slot * nb));
        slot = (slot + 1) % U;
        for (int k = 0; k < nb; ++k) {
            float m = ring[(size_t) k];
            for (int u = 1; u < U; ++u) m = std::min(m, ring[(size_t) (u * nb + k)]);
            ringMin[(size_t) k] = m;
        }
        std::copy(S.begin(), S.end(), cmin.begin());
    }
    ++n;
}

} // namespace dmd
