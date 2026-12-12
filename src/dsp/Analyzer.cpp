// Diagnostic Musique Denoise — diagnostic (see Analyzer.h)
#include "Analyzer.h"
#include <algorithm>
#include <cmath>

namespace dmd {

static constexpr double kTwoPi = 6.283185307179586476925286766559;

// ------------------------------------------------------------------ histogram of dB values
void DbHist::clear() { std::fill(h, h + kBins, 0u); n = 0; }

void DbHist::add(float db) {
    if (! std::isfinite(db)) return;
    const int b = std::clamp((int) std::floor((db - kLo) / kStep), 0, kBins - 1);
    ++h[b];
    ++n;
}

uint32_t DbHist::countBetween(float lo, float hi) const {
    const int b0 = std::clamp((int) std::floor((lo - kLo) / kStep), 0, kBins);
    const int b1 = std::clamp((int) std::floor((hi - kLo) / kStep), 0, kBins);
    uint32_t c = 0;
    for (int b = b0; b < b1; ++b) c += h[b];
    return c;
}

float DbHist::quantileBetween(float q, float lo, float hi) const {
    const int b0 = std::clamp((int) std::floor((lo - kLo) / kStep), 0, kBins);
    const int b1 = std::clamp((int) std::floor((hi - kLo) / kStep), 0, kBins);
    uint32_t tot = 0;
    for (int b = b0; b < b1; ++b) tot += h[b];
    if (tot == 0) return kLo;
    const double target = q * tot;
    double c = 0;
    for (int b = b0; b < b1; ++b) {
        c += h[b];
        if (c >= target) return kLo + (b + 0.5f) * kStep;
    }
    return kLo + (b1 - 0.5f) * kStep;
}

float DbHist::quantile(float q) const { return quantileBetween(q, kLo, kLo + kBins * kStep); }

float DbHist::otsu(float lo) const {
    const int b0 = std::clamp((int) std::floor((lo - kLo) / kStep), 0, kBins - 1);
    double tot = 0, sum = 0;
    for (int b = b0; b < kBins; ++b) { tot += h[b]; sum += (double) b * h[b]; }
    if (tot < 2) return kLo + kBins * kStep;
    double w0 = 0, s0 = 0, best = -1;
    int bestB = b0;
    for (int b = b0; b < kBins - 1; ++b) {
        w0 += h[b];
        s0 += (double) b * h[b];
        const double w1 = tot - w0;
        if (w0 <= 0 || w1 <= 0) continue;
        const double m0 = s0 / w0, m1 = (sum - s0) / w1;
        const double v = w0 * w1 * (m0 - m1) * (m0 - m1);
        if (v > best) { best = v; bestB = b; }
    }
    return kLo + (bestB + 1) * kStep;
}

// ------------------------------------------------------------------ analyzer
void Analyzer::prepare(double sampleRate, int hopSize, double maxSeconds) {
    sr = sampleRate;
    hop = hopSize;
    blockLen = (int) std::lround(0.5 * sr);
    const double base[kFam] = { 50.0, 60.0 };
    const double off[3] = { 0.0, -8.0, 8.0 };
    for (int f = 0; f < kFam; ++f)
        for (int h = 0; h < kHarm; ++h)
            for (int o = 0; o < 3; ++o)
                coeff[(f * kHarm + h) * 3 + o] = 2.0 * std::cos(kTwoPi * (base[f] * (h + 1) + off[o]) / sr);
    ratio.assign((size_t) (kMaxBlocks * kFam * kHarm), 0.0f);
    hlevel.assign((size_t) (kMaxBlocks * kFam * kHarm), -150.0f);
    blockEnd.assign((size_t) kMaxBlocks, 0);
    const size_t cap = (size_t) std::ceil(maxSeconds * sr / hop) + 1;
    recs.assign(cap, Rec());
    gap.assign(cap, 0);
    wcos = std::cos(kTwoPi / blockLen);
    wsin = std::sin(kTwoPi / blockLen);
    begin();
}

void Analyzer::begin() {
    frames = scFrames = 0;
    nrec = 0;
    level.clear(); noiseFull.clear();
    std::fill(s1, s1 + kProbes, 0.0);
    std::fill(s2, s2 + kProbes, 0.0);
    blockPos = 0; blockCount = 0;
    wc = 1; ws = 0; winSum = 0;
}

void Analyzer::raw(const float* x, int n) {
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * wc;
        const double v = x[i] * w;
        winSum += w;
        for (int p = 0; p < kProbes; ++p) {
            const double s = v + coeff[p] * s1[p] - s2[p];
            s2[p] = s1[p];
            s1[p] = s;
        }
        const double c = wc * wcos - ws * wsin;
        ws = wc * wsin + ws * wcos;
        wc = c;
        if (++blockPos >= blockLen) endBlock();
    }
}

void Analyzer::endBlock() {
    if (blockCount < kMaxBlocks && winSum > 0) {
        const double norm = 2.0 / (winSum * winSum);
        for (int f = 0; f < kFam; ++f)
            for (int h = 0; h < kHarm; ++h) {
                double pw[3];
                for (int o = 0; o < 3; ++o) {
                    const int p = (f * kHarm + h) * 3 + o;
                    pw[o] = std::max(0.0, s1[p] * s1[p] + s2[p] * s2[p] - coeff[p] * s1[p] * s2[p]);
                }
                const size_t idx = (size_t) ((blockCount * kFam + f) * kHarm + h);
                ratio[idx] = (float) (10.0 * std::log10((pw[0] + 1e-30) / (0.5 * (pw[1] + pw[2]) + 1e-30)));
                hlevel[idx] = (float) (10.0 * std::log10(pw[0] * norm + 1e-30));
            }
        blockEnd[(size_t) blockCount] = (int) nrec;
        ++blockCount;
    }
    std::fill(s1, s1 + kProbes, 0.0);
    std::fill(s2, s2 + kProbes, 0.0);
    blockPos = 0;
    wc = 1; ws = 0; winSum = 0;
}

void Analyzer::frame(const FrameInfo& f) {
    ++frames;
    level.add(f.levelDb);
    noiseFull.add(f.noiseFullDb);
    if (f.sidechain) ++scFrames;
    if (nrec >= recs.size()) return;
    Rec& r = recs[nrec++];
    r.level = f.levelDb; r.noiseBand = f.noiseBandDb; r.low = f.lowDb; r.lowMid = f.lowMidDb;
    r.hf = f.hfDb; r.mid = f.midDb; r.flat = f.flatnessDb;
    r.micE = (float) f.micE; r.errE = (float) f.errE; r.echoE = (float) f.echoE;
    r.samples = f.samples;
    r.sc = f.sidechain;
    r.noiseValid = f.noiseValid;
}

static float median(std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + (ptrdiff_t) m, v.end());
    return v[m];
}

void Analyzer::compute(Report& r) const {
    r = Report();
    const double fps = sr / hop;
    r.seconds = (float) (frames / fps);
    if (frames < 20) return;

    const float T = level.otsu(-110.0f);
    r.leadDb = level.quantileBetween(0.5f, T, 20.0f);
    r.backgroundDb = level.quantileBetween(0.5f, -160.0f, T);
    const double leadSec = level.countBetween(T, 20.0f) / fps;
    r.valid = r.seconds >= 3.0f && leadSec >= 0.5 && r.leadDb - r.backgroundDb > 10.0f;

    // steady background (air, hiss)
    r.noiseDb = noiseFull.quantile(0.5f);
    const float snr = r.leadDb - r.noiseDb;
    r.noiseFound = r.valid && ((r.noiseDb > -78.0f && snr < 55.0f) || snr < 42.0f);

    // Silences between the phrases: below the boundary, and away from the phrases (50 ms
    // before an attack, 150 ms after the end, so breaths and reverb tails are not counted).
    const int before = (int) std::lround(0.05 * fps), after = (int) std::lround(0.15 * fps);
    const int n = (int) nrec;
    long long lastLead = -(1LL << 40);
    for (int i = 0; i < n; ++i) {
        if (recs[(size_t) i].level > T) lastLead = i;
        gap[(size_t) i] = (uint8_t) (i - lastLead > after);
    }
    long long nextLead = 1LL << 40;
    for (int i = n - 1; i >= 0; --i) {
        if (recs[(size_t) i].level > T) nextLead = i;
        if (nextLead - i <= before) gap[(size_t) i] = 0;
    }

    DbHist gapLevel, activeLevel, low, lowMid;
    long long gapFrames = 0, gapValid = 0, activeGap = 0, fluxCount = 0, scGap = 0;
    double hfFluxSum = 0, midFluxSum = 0, flatSum = 0, activeFlatSum = 0;
    double scMic = 0, scErr = 0, scEcho = 0, scSamples = 0;
    int run = 0;
    // digital silence (edited takes: exact zeros) says nothing about the room; the frames that
    // touch it are left out too, or the jump in and out of it would look like movement
    for (int i = 0; i < n; ++i)
        if (recs[(size_t) i].level < -110.0f)
            for (int j = std::max(0, i - 2); j <= std::min(n - 1, i + 2); ++j) gap[(size_t) j] = 0;
    for (int i = 0; i < n; ++i) {
        if (! gap[(size_t) i]) { run = 0; continue; }
        const Rec& f = recs[(size_t) i];
        ++gapFrames;
        gapLevel.add(f.level);
        low.add(f.low);
        lowMid.add(f.lowMid);
        flatSum += f.flat;
        // how much the sound moves within the silences (4 hops apart)
        if (run >= 4) {
            hfFluxSum += std::fabs(f.hf - recs[(size_t) i - 4].hf);
            midFluxSum += std::fabs(f.mid - recs[(size_t) i - 4].mid);
            ++fluxCount;
        }
        ++run;
        if (f.noiseValid) ++gapValid;
        if (f.noiseValid && f.level > f.noiseBand + 6.0f) {
            ++activeGap;
            activeLevel.add(f.level);
            activeFlatSum += f.flat;
        }
        if (f.sc) {
            ++scGap;
            scMic += f.micE;
            scErr += f.errE;
            scEcho += f.echoE;
            scSamples += f.samples;
        }
    }

    // what happens between the phrases
    const double gapSec = gapFrames / fps;
    r.ambiencePercent = gapValid > 0 ? (float) (100.0 * activeGap / gapValid) : 0.0f;
    r.ambienceDb = activeLevel.quantile(0.5f);
    if (activeGap > 0) r.activeFlatnessDb = (float) (activeFlatSum / activeGap);
    if (gapFrames > 0) {
        const float q10 = gapLevel.quantile(0.1f);
        r.gapActivePercent = (float) (100.0 * gapLevel.countBetween(q10 + 6.0f, 20.0f) / gapFrames);
        r.flatnessDb = (float) (flatSum / gapFrames);
    }
    if (fluxCount > 0) {
        r.hfFlux = (float) (hfFluxSum / fluxCount);
        r.midFlux = (float) (midFluxSum / fluxCount);
    }
    // How the silences move tells what is in them (measured on ~25 ms steps):
    //  - air, hiss, hum, rumble: steady (well under 1.5 dB);
    //  - people talking, noises around: syllables and impacts, the midrange jumps (> 2.5 dB);
    //  - music: drums move the top end while the midrange stays fairly steady, or the
    //    spectrum is made of notes (far from flat) without being a hum.
    //  - the singer's own breaths move too, but they are breath noise (a nearly flat spectrum),
    //    where people talking are voiced (harmonics: far from flat).
    const bool speechLike = r.midFlux >= 2.5f || r.hfFlux >= 3.5f;
    r.ambienceFound = r.valid && gapSec >= 1.0 && r.ambiencePercent >= 8.0f && speechLike
                   && r.activeFlatnessDb < -8.5f;
    r.musicInGaps = r.valid && gapSec >= 1.0 && ! speechLike && r.backgroundDb > -80.0f
                 && (r.hfFlux >= 1.5f || r.flatnessDb < -12.0f);

    // instrumental leaking from the headphones
    r.sidechain = scFrames / fps >= 1.0;
    if (r.sidechain && scGap / fps >= 0.5 && scSamples > 0) {
        r.bleedDb = (float) (10.0 * std::log10(scEcho / scSamples + 1e-30));
        r.bleedCancelDb = (float) (10.0 * std::log10((scMic + 1e-30) / (scErr + 1e-30)));
        // A real leak: what the canceller takes away (mic - error) is about as much as its
        // estimate of the leak (the estimate matches something in the mic). With no leak at all,
        // the estimate is unrelated to the mic and only adds to the error: the share is <= 0.
        // This does not depend on how much hum or air is mixed in, unlike the cancelled ratio.
        r.bleedMatch = scEcho > 0 ? (float) ((scMic - scErr) / scEcho) : 0.0f;
        r.bleedFound = r.bleedDb > -85.0f && r.bleedDb > r.noiseDb - 20.0f && r.bleedMatch > 0.3f;
    }

    // rumble
    if (gapSec >= 0.5) {
        // rumble is low energy that stands out of the background, not the bottom end of a
        // broadband hiss
        r.rumbleDb = low.quantile(0.5f);
        r.rumbleAboveDb = r.rumbleDb - lowMid.quantile(0.5f);
        r.rumbleFound = r.valid && r.rumbleDb > -72.0f && r.rumbleAboveDb > 3.0f;
    }

    // mains hum
    if (blockCount > 0) {
        std::vector<int> use;
        int start = 0;
        for (int b = 0; b < blockCount; ++b) {
            const int end = std::min(blockEnd[(size_t) b], n);
            int g = 0;
            for (int i = start; i < end; ++i) g += gap[(size_t) i];
            if (end > start && g >= 0.7 * (end - start)) use.push_back(b);
            start = end;
        }
        if (use.size() < 2) {
            use.clear();
            for (int b = 0; b < blockCount; ++b) use.push_back(b);
        }
        std::vector<float> tmp;
        float bestScore = -1.0f;
        for (int f = 0; f < kFam; ++f) {
            float score = 0, maxRatio = -100, lvl = -150;
            bool found = false;
            for (int h = 0; h < kHarm; ++h) {
                tmp.clear();
                for (int b : use) tmp.push_back(ratio[(size_t) ((b * kFam + f) * kHarm + h)]);
                const float med = median(tmp);
                tmp.clear();
                for (int b : use) tmp.push_back(hlevel[(size_t) ((b * kFam + f) * kHarm + h)]);
                const float l = median(tmp);
                score += std::max(0.0f, med - 3.0f);
                if (med > maxRatio) maxRatio = med;
                if (med >= 6.0f) lvl = std::max(lvl, l);
                if (med >= 10.0f && l >= -100.0f) found = true;
            }
            if (score > bestScore) {
                bestScore = score;
                r.humHz = f == 0 ? 50.0f : 60.0f;
                r.humAboveDb = maxRatio;
                r.humDb = lvl;
                r.humFound = found;
            }
        }
        if (! r.humFound) r.humHz = 0.0f;
    }

    if (r.humFound && r.hfFlux < 1.5f) r.musicInGaps = false;   // the notes were the hum
    if (! r.sidechain) {
        r.bleedFound = r.musicInGaps;
        if (r.bleedFound) r.bleedDb = r.backgroundDb;
        // the floor of the silences is then the music itself, not air
        if (r.bleedFound && r.noiseDb > r.backgroundDb - 10.0f) r.noiseFound = false;
    }

    if (r.valid) {
        float lo = r.backgroundDb + 6.0f, hi = r.leadDb - 8.0f;
        if (lo > hi) lo = hi = 0.5f * (r.backgroundDb + r.leadDb);
        r.gateThresholdDb = std::clamp(T, lo, hi);
    }
}

} // namespace dmd
