#include "Measure.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace wah {

namespace {

// In place, radix 2, n a power of two.
void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> w = std::polar(1.0, -2.0 * std::numbers::pi / (double)len);
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> wk = 1.0;
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * wk;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                wk *= w;
            }
        }
    }
}

}  // namespace

PeakInfo measurePeak(const WahModel& model, const PartValues& parts, double pot,
                     const std::function<bool()>& cancelled) {
    constexpr double fs = 96000.0, amp = 1e-4;
    constexpr int N = 1 << 15, padded = 1 << 17, settle = 4000;
    // the response to an impulse: an excited engine minus one left at rest (the output's
    // operating point drops out, and any slow settling with it)
    Wah a, b;
    const WahConfig cfg{.source = Source::Line, .parts = parts};
    a.prepare(model, fs, cfg);
    b.prepare(model, fs, cfg);
    a.setControls(pot, 0.0, 0.0);
    b.setControls(pot, 0.0, 0.0);
    for (int n = 0; n < settle; ++n) { a.process(0.0); b.process(0.0); }
    std::vector<std::complex<double>> h((size_t)padded, 0.0);
    double head = 0, mid = 0, tail = 0;
    PeakInfo pk;
    for (int n = 0; n < N; ++n) {
        if ((n & 4095) == 0 && cancelled && cancelled()) return pk;
        const double v = (a.process(n == 0 ? amp : 0.0) - b.process(0.0)) / amp;
        if (!std::isfinite(v)) { pk.stable = false; return pk; }
        h[(size_t)n] = v;
        const double m = std::abs(v);
        if (n < N / 8) head = std::max(head, m);
        else if (n >= N * 5 / 8 && n < N * 6 / 8) mid = std::max(mid, m);
        else if (n >= N - N / 8) tail = std::max(tail, m);
    }
    pk.stable = tail < 1e-4 * head || tail < 0.95 * mid;
    fft(h);
    const double binHz = fs / padded;
    const size_t lo = (size_t)(60.0 / binHz), hi = (size_t)(12e3 / binHz);
    size_t k = lo;
    for (size_t i = lo; i <= hi; ++i) if (std::abs(h[i]) > std::abs(h[k])) k = i;
    const double peak = std::abs(h[k]), half = peak / std::sqrt(2.0);
    // -3 dB points, interpolated between bins
    size_t l = k, r = k;
    while (l > 1 && std::abs(h[l]) > half) --l;
    while (r < (size_t)padded / 2 - 1 && std::abs(h[r]) > half) ++r;
    auto cross = [&](size_t below, size_t above) {
        const double mb = std::abs(h[below]), ma = std::abs(h[above]);
        return ((double)below + (half - mb) / (ma - mb) * ((double)above - (double)below)) * binHz;
    };
    const double fl = cross(l, l + 1), fr = cross(r, r - 1);
    pk.hz = (double)k * binHz;
    pk.q = fr > fl ? pk.hz / (fr - fl) : 0.0;
    return pk;
}

}  // namespace wah
