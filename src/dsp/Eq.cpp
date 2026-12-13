// Diagnostic Musique EQ — the equaliser engine. See Eq.h.
#include "Eq.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace deq {

static constexpr double kPi = 3.14159265358979323846;
static constexpr int kBlock = 16;           // coefficients follow the smoothed values every 16 samples
static inline double sq(double x) { return x * x; }

int slopeOrder(int s) {
    static const int order[kNumSlopes] = { 1, 2, 3, 4, 6, 8 };
    return order[std::clamp(s, 0, kNumSlopes - 1)];
}

double Biquad::magnitude2(double w) const {
    const double s = std::sin(w * 0.5), p1 = s * s, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    const double B0 = sq(b0 + b1 + b2), B1 = sq(b0 - b1 + b2), B2 = -4.0 * b0 * b2;
    const double A0 = sq(1.0 + a1 + a2), A1 = sq(1.0 - a1 + a2), A2 = -4.0 * a2;
    const double num = B0 * p0 + B1 * p1 + B2 * p2, den = A0 * p0 + A1 * p1 + A2 * p2;
    return std::max(num, 0.0) / std::max(den, 1e-300);
}

// ------------------------------------------------------------------ analog prototypes
enum Kind { kBell, kLS, kHS, kLP2, kHP2, kLP1, kHP1, kNotch, kBP };
struct SecSpec { int kind; double A, q; };

// squared magnitude of one analog section at x = f / f0
static double analog2(const SecSpec& s, double x) {
    const double x2 = x * x, d = sq(1.0 - x2), A = s.A, q = s.q;
    switch (s.kind) {
        case kBell: return (d + sq(x * A / q)) / (d + sq(x / (A * q)));
        case kLS: { const double t = A * sq(x / q); return A * A * (sq(A - x2) + t) / (sq(1.0 - A * x2) + t); }
        case kHS: { const double t = A * sq(x / q); return A * A * (sq(1.0 - A * x2) + t) / (sq(A - x2) + t); }
        case kLP2: return 1.0 / (d + sq(x / q));
        case kHP2: return x2 * x2 / (d + sq(x / q));
        case kLP1: return 1.0 / (1.0 + x2);
        case kHP1: return x2 / (1.0 + x2);
        case kNotch: return d / (d + sq(x / q));
        case kBP: default: return sq(x / q) / (d + sq(x / q));
    }
}

static int sectionsOf(const BandParams& b, double gainDb, SecSpec out[kMaxSections]) {
    const double A = std::pow(10.0, gainDb / 40.0);
    const double q = std::clamp((double) b.q, 0.05, 50.0);
    switch (b.type) {
        case Bell:      out[0] = { kBell, A, q }; return 1;
        case LowShelf:  out[0] = { kLS, A, q }; return 1;
        case HighShelf: out[0] = { kHS, A, q }; return 1;
        case Notch:     out[0] = { kNotch, 1.0, q }; return 1;
        case LowCut: case HighCut: default: {
            const bool hp = b.type == LowCut;
            const int N = slopeOrder(b.slope);
            int n = 0;
            if (N & 1) out[n++] = { hp ? kHP1 : kLP1, 1.0, 0.7071 };
            const int pairs = N / 2;
            for (int k = 1; k <= pairs; ++k) {
                // Butterworth; the width (Q) sets the resonance of the sharpest pair
                const double phi = (N & 1) ? k * kPi / N : (2 * k - 1) * kPi / (2.0 * N);
                double qk = 1.0 / (2.0 * std::cos(phi));
                if (k == pairs) qk *= q / 0.70710678;
                out[n++] = { hp ? kHP2 : kLP2, 1.0, qk };
            }
            return n;
        }
    }
}

// ------------------------------------------------------------------ matched digital design
// poles by impulse invariance, zeros so that |H|^2 matches at DC, at Nyquist and at wm
static Biquad matched2(double wn, double zeta, double h0, double hN, double wm, double hm) {
    Biquad c;
    wn = std::min(wn, kPi * 0.995);
    const double e = std::exp(-zeta * wn);
    if (zeta <= 1.0) c.a1 = -2.0 * e * std::cos(std::min(wn * std::sqrt(1.0 - zeta * zeta), kPi * 0.999));
    else             c.a1 = -2.0 * e * std::cosh(wn * std::sqrt(zeta * zeta - 1.0));
    c.a2 = e * e;
    const double A0 = sq(1.0 + c.a1 + c.a2), A1 = sq(1.0 - c.a1 + c.a2), A2 = -4.0 * c.a2;
    const double s = std::sin(wm * 0.5), p1 = s * s, p0 = 1.0 - p1, p2 = std::max(4.0 * p0 * p1, 1e-12);
    const double B0 = A0 * h0, B1 = A1 * hN;
    const double B2 = (hm * (A0 * p0 + A1 * p1 + A2 * p2) - B0 * p0 - B1 * p1) / p2;
    const double r0 = std::sqrt(B0), r1 = std::sqrt(B1);
    const double W = 0.5 * (r0 + r1);
    c.b0 = 0.5 * (W + std::sqrt(std::max(0.0, W * W + B2)));
    c.b1 = 0.5 * (r0 - r1);
    c.b2 = c.b0 > 1e-300 ? -B2 / (4.0 * c.b0) : 0.0;
    return c;
}

static Biquad matched1(double wc, double h0, double hN) {
    Biquad c;
    c.a1 = -std::exp(-std::min(wc, kPi * 0.995));
    c.a2 = 0.0;
    const double r0 = std::sqrt(sq(1.0 + c.a1) * h0), r1 = std::sqrt(sq(1.0 - c.a1) * hN);
    c.b0 = 0.5 * (r0 + r1);
    c.b1 = 0.5 * (r0 - r1);
    c.b2 = 0.0;
    return c;
}

static double zeta2(double q) { return 1.0 / (2.0 * q); }

static Biquad designSection(const SecSpec& s, double fs, double f0) {
    f0 = std::clamp(f0, 5.0, 0.49 * fs);
    const double w0 = 2.0 * kPi * f0 / fs;
    const double h0 = analog2(s, 0.0), hN = analog2(s, 0.5 * fs / f0);
    if (s.kind == kLP1 || s.kind == kHP1) return matched1(w0, h0, hN);
    if (s.kind == kBell && s.A < 1.0) {
        // a dip is the exact inverse of the boost of the same depth: design the boost (whose
        // sharp part is in the poles, matched best), then swap zeros and poles
        const Biquad u = designSection({ kBell, 1.0 / s.A, s.q }, fs, f0);
        Biquad c;
        c.b0 = 1.0 / u.b0; c.b1 = u.a1 / u.b0; c.b2 = u.a2 / u.b0;
        c.a1 = u.b1 / u.b0; c.a2 = u.b2 / u.b0;
        return c;
    }
    if (s.kind == kHP2) {
        // high-pass: a double zero at DC keeps the full 12 dB/oct below the cut; matched at Nyquist
        Biquad c = matched2(w0, zeta2(s.q), 0.0, hN, w0, analog2(s, 1.0));
        const double r1 = std::sqrt(sq(1.0 - c.a1 + c.a2) * hN);
        c.b0 = r1 / 4.0; c.b1 = -2.0 * c.b0; c.b2 = c.b0;
        return c;
    }
    double wn = w0, zeta = 1.0 / (2.0 * s.q);
    if (s.kind == kBell) zeta = 1.0 / (2.0 * s.A * s.q);
    else if (s.kind == kLS) wn = w0 / std::sqrt(s.A);
    else if (s.kind == kHS) wn = w0 * std::sqrt(s.A);
    return matched2(wn, zeta, h0, hN, w0, analog2(s, 1.0));
}

int designBand(const BandParams& b, double fs, double gainDb, Biquad out[kMaxSections]) {
    SecSpec spec[kMaxSections];
    const int n = sectionsOf(b, gainDb, spec);
    for (int i = 0; i < n; ++i) out[i] = designSection(spec[i], fs, b.freq);
    return n;
}

double analogBandDb(const BandParams& b, double hz, double gainDb) {
    SecSpec spec[kMaxSections];
    const int n = sectionsOf(b, gainDb, spec);
    double m = 1.0;
    for (int i = 0; i < n; ++i) m *= analog2(spec[i], hz / std::max(1.0, (double) b.freq));
    return 10.0 * std::log10(std::max(m, 1e-30));
}

double bandDb(const Biquad* s, int n, double fs, double hz) {
    const double w = 2.0 * kPi * std::min(hz, 0.4999 * fs) / fs;
    double m = 1.0;
    for (int i = 0; i < n; ++i) m *= s[i].magnitude2(w);
    return 10.0 * std::log10(std::max(m, 1e-30));
}

float autoGainFor(const Params& p, double) {
    // average change of the static curve over the musical range, middle frequencies counted most;
    // bands on one side of the stereo image count half
    double sum = 0.0, wsum = 0.0;
    for (int k = 0; k < 48; ++k) {
        const double hz = 40.0 * std::pow(400.0, k / 47.0);    // 40 Hz .. 16 kHz
        const double w = (hz >= 150.0 && hz <= 6000.0) ? 1.0 : 0.5;
        double db = 0.0;
        for (const auto& b : p.band) {
            if (! b.on) continue;
            const double d = analogBandDb(b, hz, b.gain);
            db += b.place == Stereo ? d : 0.5 * d;
        }
        sum += w * std::max(db, -40.0);
        wsum += w;
    }
    return (float) std::clamp(-sum / wsum, -24.0, 24.0);
}

// ------------------------------------------------------------------ engine
void Equalizer::prepare(double sampleRate, int) {
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    scopePre.assign(kScope, 0.0f);
    scopePost.assign(kScope, 0.0f);
    reset();
}

void Equalizer::reset() {
    for (int i = 0; i < kBands; ++i) {
        Band& b = band[i];
        const BandParams& t = target.band[i];
        b = Band();
        b.type = t.type; b.slope = t.slope; b.place = t.place; b.on = t.on;
        b.freqLog = std::log(std::clamp((double) t.freq, 5.0, 0.49 * fs));
        b.gain = t.gain;
        b.qLog = std::log(std::clamp((double) t.q, 0.05, 50.0));
        b.mix = t.on ? 1.0 : 0.0;
        designNow(i);
        dynOffset[i].store(0.0f);
    }
    autoKnown = false;
    lastAuto = target.autoGain ? autoGainFor(target, fs) : 0.0f;
    outGain = std::pow(10.0, (target.outputDb + lastAuto) / 20.0);
    soloBand = -1; soloMix = 0.0;
    std::memset(soloZ, 0, sizeof(soloZ));
}

void Equalizer::designNow(int i) {
    Band& b = band[i];
    BandParams p = target.band[i];
    p.type = b.type; p.slope = b.slope;
    p.freq = (float) std::exp(b.freqLog);
    p.q = (float) std::exp(b.qLog);
    b.nSec = designBand(p, fs, b.gain + b.offsetDb, b.sec);
    b.detector = designSection({ kBP, 1.0, b.type == Bell ? std::max(0.5, (double) p.q) : 0.7 }, fs, p.freq);
    b.designedOffset = b.offsetDb;
    b.atk = 1.0 - std::exp(-1.0 / (std::max(0.005, 2.0 / p.freq) * fs));
    b.rel = 1.0 - std::exp(-1.0 / (std::max(0.08, 8.0 / p.freq) * fs));
    b.dirty = false;
}

void Equalizer::updateBand(int i, int len) {
    Band& b = band[i];
    const BandParams& t = target.band[i];
    const bool structural = t.type != b.type || (t.slope != b.slope && (t.type == LowCut || t.type == HighCut)) || t.place != b.place;
    const double mixTarget = (t.on && ! structural) ? 1.0 : 0.0;
    const double fadeStep = (double) len / (0.02 * fs);
    b.mix = mixTarget > b.mix ? std::min(mixTarget, b.mix + fadeStep) : std::max(mixTarget, b.mix - fadeStep);
    b.on = t.on;

    const double tf = std::log(std::clamp((double) t.freq, 5.0, 0.49 * fs));
    const double tq = std::log(std::clamp((double) t.q, 0.05, 50.0));
    if (b.mix <= 0.0) {
        // silent band: take the new settings at once
        if (structural || b.freqLog != tf || b.gain != t.gain || b.qLog != tq || b.slope != t.slope) {
            b.type = t.type; b.slope = t.slope; b.place = t.place;
            b.freqLog = tf; b.gain = t.gain; b.qLog = tq;
            std::memset(b.z, 0, sizeof(b.z));
            b.dirty = true;
        }
        b.offsetDb = 0.0; b.env = 0.0;
    } else {
        const double a = 1.0 - std::exp(-(double) len / (0.03 * fs));
        auto glide = [&](double& v, double to, double eps) {
            if (v == to) return;
            v += a * (to - v);
            if (std::abs(to - v) < eps) v = to;
            b.dirty = true;
        };
        glide(b.freqLog, tf, 1e-5);
        glide(b.gain, (double) t.gain, 1e-4);
        glide(b.qLog, tq, 1e-5);
        if (t.slope != b.slope && ! (t.type == LowCut || t.type == HighCut)) b.slope = t.slope;

        double off = 0.0;
        if (isDynamic(t)) {
            const double level = 10.0 * std::log10(2.0 * b.env + 1e-20);
            const double over = level - t.dynThreshold;
            const double g = over <= -3.0 ? 0.0 : (over < 3.0 ? sq(over + 3.0) / 12.0 : over);   // soft knee
            off = t.dynRange < 0 ? -std::min((double) -t.dynRange, g) : std::min((double) t.dynRange, g);
            b.offsetDb = off;
        } else if (b.offsetDb != 0.0) {
            b.offsetDb += a * (0.0 - b.offsetDb);
            if (std::abs(b.offsetDb) < 0.005) b.offsetDb = 0.0;
        }
        if (std::abs(b.offsetDb - b.designedOffset) > 0.01) b.dirty = true;
    }
    if (b.dirty) designNow(i);
    dynOffset[i].store((float) b.offsetDb, std::memory_order_relaxed);
}

static inline double runSections(const Biquad* s, int n, double (*z)[2], double x) {
    for (int k = 0; k < n; ++k) {
        const Biquad& c = s[k];
        const double y = c.b0 * x + z[k][0];
        z[k][0] = c.b1 * x - c.a1 * y + z[k][1];
        z[k][1] = c.b2 * x - c.a2 * y;
        x = y;
    }
    return x;
}

static inline double runOne(const Biquad& c, double* z, double x) {
    const double y = c.b0 * x + z[0];
    z[0] = c.b1 * x - c.a1 * y + z[1];
    z[1] = c.b2 * x - c.a2 * y;
    return y;
}

void Equalizer::copyScope(float* pre, float* post, int n) const {
    n = std::min(n, kScope);
    const int end = scopePos.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        const int k = (end - n + i + kScope) % kScope;
        pre[i] = scopePre[(size_t) k];
        post[i] = scopePost[(size_t) k];
    }
}

void Equalizer::process(float* const* io, int numChannels, int numSamples) {
    if (numChannels <= 0 || numSamples <= 0) return;
    const int nch = std::min(numChannels, 2);
    const bool stereo = nch == 2;
    float peak = 0.0f;
    int sp = scopePos.load(std::memory_order_relaxed);

    // auto gain follows the band settings (not the signal), so it never pumps
    if (target.autoGain) {
        if (! autoKnown || std::memcmp(target.band, lastAutoParams.band, sizeof(target.band)) != 0) {
            lastAuto = autoGainFor(target, fs);
            lastAutoParams = target;
            autoKnown = true;
        }
    }
    const float autoDb = target.autoGain ? lastAuto : 0.0f;
    autoGainDb.store(autoDb, std::memory_order_relaxed);
    const double gTarget = std::pow(10.0, (target.outputDb + autoDb) / 20.0);

    for (int pos = 0; pos < numSamples; pos += kBlock) {
        const int m = std::min(kBlock, numSamples - pos);
        double mix0[kBands], mix1[kBands];
        for (int i = 0; i < kBands; ++i) { mix0[i] = band[i].mix; updateBand(i, m); mix1[i] = band[i].mix; }

        // solo (listen to a band's region): fade out, switch, fade in
        const int wantSolo = (target.solo >= 0 && target.solo < kBands && target.band[target.solo].on) ? target.solo : -1;
        const double soloStep = (double) m / (0.02 * fs);
        const double s0 = soloMix;
        if (wantSolo != soloBand) {
            soloMix = std::max(0.0, soloMix - soloStep);
            if (soloMix <= 0.0) { soloBand = wantSolo; std::memset(soloZ, 0, sizeof(soloZ)); }
        } else {
            soloMix = soloBand >= 0 ? std::min(1.0, soloMix + soloStep) : 0.0;
        }
        if (soloBand >= 0) {
            const Band& b = band[soloBand];
            soloFilter = designSection({ kBP, 1.0, b.type == Bell || b.type == Notch ? std::max(0.7, std::exp(b.qLog)) : 0.9 }, fs, std::exp(b.freqLog));
        }
        const double s1 = soloMix;
        const double g0 = outGain;
        const double g1 = outGain + (gTarget - outGain) * (1.0 - std::exp(-(double) m / (0.05 * fs)));
        outGain = std::abs(g1 - gTarget) < 1e-7 ? gTarget : g1;

        for (int k = 0; k < m; ++k) {
            const int idx = pos + k;
            const double f = (double) (k + 1) / (double) m;
            double L = io[0][idx];
            double R = stereo ? io[1][idx] : L;
            const double inL = L, inR = R;
            scopePre[(size_t) sp] = (float) (0.5 * (L + R));

            for (int i = 0; i < kBands; ++i) {
                Band& b = band[i];
                const double mix = mix0[i] + (mix1[i] - mix0[i]) * f;
                if (mix <= 0.0) continue;
                const bool dyn = isDynamic(target.band[i]);
                switch (b.place) {
                    case Stereo: default: {
                        if (dyn) { const double d = runOne(b.detector, b.dz, stereo ? 0.5 * (L + R) : L); const double x2 = d * d;
                                   b.env += (x2 > b.env ? b.atk : b.rel) * (x2 - b.env); }
                        const double yL = runSections(b.sec, b.nSec, b.z[0], L);
                        L += mix * (yL - L);
                        if (stereo) { const double yR = runSections(b.sec, b.nSec, b.z[1], R); R += mix * (yR - R); }
                        break;
                    }
                    case Mid: case Side: {
                        if (! stereo && b.place == Side) break;
                        double M = stereo ? 0.5 * (L + R) : L, S = stereo ? 0.5 * (L - R) : 0.0;
                        double& v = b.place == Mid ? M : S;
                        if (dyn) { const double d = runOne(b.detector, b.dz, v); const double x2 = d * d;
                                   b.env += (x2 > b.env ? b.atk : b.rel) * (x2 - b.env); }
                        const double y = runSections(b.sec, b.nSec, b.z[0], v);
                        v += mix * (y - v);
                        if (stereo) { L = M + S; R = M - S; } else L = M;
                        break;
                    }
                    case Left: case Right: {
                        if (! stereo && b.place == Right) { /* mono: one channel, treated as left */ }
                        double& v = (stereo && b.place == Right) ? R : L;
                        if (dyn) { const double d = runOne(b.detector, b.dz, v); const double x2 = d * d;
                                   b.env += (x2 > b.env ? b.atk : b.rel) * (x2 - b.env); }
                        const double y = runSections(b.sec, b.nSec, b.z[0], v);
                        v += mix * (y - v);
                        break;
                    }
                }
            }

            const double sm = s0 + (s1 - s0) * f;
            if (sm > 0.0 || soloBand >= 0) {
                const double bl = runOne(soloFilter, soloZ[0], inL);
                const double br = stereo ? runOne(soloFilter, soloZ[1], inR) : bl;
                L += sm * (bl - L);
                R += sm * (br - R);
            }

            const double g = g0 + (g1 - g0) * f;
            L *= g; R *= g;
            io[0][idx] = (float) L;
            if (stereo) io[1][idx] = (float) R;
            scopePost[(size_t) sp] = (float) (0.5 * (L + (stereo ? R : L)));
            sp = (sp + 1) % kScope;
            peak = std::max(peak, (float) std::max(std::abs(L), std::abs(R)));
        }
    }
    // a third channel or more is left untouched
    scopePos.store(sp, std::memory_order_release);
    float prev = peakOut.load(std::memory_order_relaxed);
    while (peak > prev && ! peakOut.compare_exchange_weak(prev, peak)) {}
}

} // namespace deq
