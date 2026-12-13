// Diagnostic Musique Denoise — FFT (radix-2, real input). No external dependency.
#pragma once
#include <cstddef>
#include <complex>
#include <vector>

namespace dmd {

using cpx = std::complex<float>;

// Plain complex arithmetic (std::complex operator* may call a slow NaN-checking helper).
inline cpx cmul(cpx a, cpx b) {
    return { a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real() };
}
inline cpx cmulConj(cpx a, cpx b) { // conj(a) * b
    return { a.real() * b.real() + a.imag() * b.imag(), a.real() * b.imag() - a.imag() * b.real() };
}
inline float norm2(cpx a) { return a.real() * a.real() + a.imag() * a.imag(); }

class ComplexFft {
public:
    void init(int n);                              // n: power of two
    int size() const { return n; }
    void transform(cpx* a, bool inverse) const;    // in place, unnormalised in both directions
private:
    int n = 0;
    std::vector<cpx> tw;
    std::vector<int> rev;
};

class RealFft {
public:
    void init(int n);                              // n: power of two, >= 4
    int size() const { return n; }
    int bins() const { return n / 2 + 1; }
    void forward(const float* in, cpx* out);       // n samples -> n/2+1 bins (unnormalised)
    void inverse(const cpx* in, float* out);       // n/2+1 bins -> n samples; inverse(forward(x)) == x
private:
    int n = 0, h = 0;
    ComplexFft fft;
    std::vector<cpx> w, z;
};

} // namespace dmd
