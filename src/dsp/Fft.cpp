// Diagnostic Musique Denoise — FFT (radix-2, real input)
#include "Fft.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace dmd {

static constexpr double kTwoPi = 6.283185307179586476925286766559;

void ComplexFft::init(int size) {
    n = size;
    tw.assign((size_t) std::max(1, n / 2), cpx());
    for (int k = 0; k < n / 2; ++k) {
        const double a = -kTwoPi * k / n;
        tw[(size_t) k] = cpx((float) std::cos(a), (float) std::sin(a));
    }
    int bits = 0;
    while ((1 << bits) < n) ++bits;
    rev.assign((size_t) n, 0);
    for (int i = 0; i < n; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        rev[(size_t) i] = r;
    }
}

void ComplexFft::transform(cpx* a, bool inverse) const {
    for (int i = 0; i < n; ++i) {
        const int r = rev[(size_t) i];
        if (i < r) std::swap(a[i], a[r]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const int half = len >> 1, step = n / len;
        for (int j = 0; j < half; ++j) {
            cpx t = tw[(size_t) (j * step)];
            if (inverse) t = std::conj(t);
            for (int i = j; i < n; i += len) {
                const cpx u = a[i], v = cmul(a[i + half], t);
                a[i] = u + v;
                a[i + half] = u - v;
            }
        }
    }
}

void RealFft::init(int size) {
    n = size;
    h = n / 2;
    fft.init(h);
    w.assign((size_t) h + 1, cpx());
    for (int k = 0; k <= h; ++k) {
        const double a = -kTwoPi * k / n;
        w[(size_t) k] = cpx((float) std::cos(a), (float) std::sin(a));
    }
    z.assign((size_t) h, cpx());
}

void RealFft::forward(const float* in, cpx* out) {
    for (int m = 0; m < h; ++m) z[(size_t) m] = cpx(in[2 * m], in[2 * m + 1]);
    fft.transform(z.data(), false);
    out[0] = cpx(z[0].real() + z[0].imag(), 0.0f);
    out[h] = cpx(z[0].real() - z[0].imag(), 0.0f);
    for (int k = 1; k < h; ++k) {
        const cpx a = z[(size_t) k], b = std::conj(z[(size_t) (h - k)]);
        const cpx e = (a + b) * 0.5f;
        const cpx d = a - b;                                  // 2i * O[k]
        const cpx o(d.imag() * 0.5f, -d.real() * 0.5f);       // d / (2i)
        out[k] = e + cmul(w[(size_t) k], o);
    }
}

void RealFft::inverse(const cpx* in, float* out) {
    for (int k = 0; k < h; ++k) {
        const cpx a = in[k], b = std::conj(in[h - k]);
        const cpx e = (a + b) * 0.5f;
        const cpx o = cmul((a - b) * 0.5f, std::conj(w[(size_t) k]));
        z[(size_t) k] = cpx(e.real() - o.imag(), e.imag() + o.real());   // e + i*o
    }
    fft.transform(z.data(), true);
    const float s = 1.0f / (float) h;
    for (int m = 0; m < h; ++m) {
        out[2 * m] = z[(size_t) m].real() * s;
        out[2 * m + 1] = z[(size_t) m].imag() * s;
    }
}

} // namespace dmd
