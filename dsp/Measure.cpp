#include "Measure.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace wah {

namespace {

constexpr double kFs = 96000.0;    // measurePeak, isStable
constexpr double kImpulse = 1e-4;  // volts: small enough to stay linear
constexpr int kLength = 1 << 15;   // samples of impulse response looked at
constexpr int kSettle = 4000;      // samples at rest after the controls move

// Two engines with the same setup: one gets the impulse, the other stays at rest.
class ImpulseProbe {
public:
    ImpulseProbe(const WahModel& model, double fs, const WahConfig& cfg, double pot, double q, double range,
                 int settle) {
        a.prepare(model, fs, cfg);
        b.prepare(model, fs, cfg);
        a.setControls(pot, q, range);
        b.setControls(pot, q, range);
        for (int n = 0; n < settle; ++n) {
            a.process(0.0);
            b.process(0.0);
        }
    }
    // The next sample of the impulse response.
    double next() { return (a.process(n++ == 0 ? kImpulse : 0.0) - b.process(0.0)) / kImpulse; }

private:
    Wah a, b;
    int n = 0;
};

// Stability from the impulse response's envelope: it still dies away at the end (a sharp, low
// peak rings longer than the window), or is down at the solver's noise floor.
class StabilityWindow {
public:
    explicit StabilityWindow(int length) : len(length) {}
    void add(int n, double v) {
        const double m = std::abs(v);
        if (n < len / 8) head = std::max(head, m);
        else if (n >= len * 5 / 8 && n < len * 6 / 8) mid = std::max(mid, m);
        else if (n >= len - len / 8) tail = std::max(tail, m);
    }
    bool stable() const { return tail < 1e-4 * head || tail < 0.95 * mid; }

private:
    int len;
    double head = 0.0, mid = 0.0, tail = 0.0;
};

WahConfig measureConfig(const MeasureOptions& o) { return {.source = Source::Line, .parts = o.parts}; }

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

std::vector<double> impulseResponse(const WahModel& model, double fs, const WahConfig& cfg, double pot, int length) {
    ImpulseProbe probe(model, fs, cfg, pot, 0.0, 0.0, 0);
    std::vector<double> h((size_t)length);
    for (double& v : h) v = probe.next();
    return h;
}

bool isStable(const WahModel& model, double pot, const MeasureOptions& o) {
    ImpulseProbe probe(model, kFs, measureConfig(o), pot, o.q, o.range, kSettle);
    StabilityWindow window(kLength);
    for (int n = 0; n < kLength; ++n) {
        if ((n & 4095) == 0 && o.cancelled && o.cancelled()) return false;
        const double v = probe.next();
        if (!std::isfinite(v)) return false;
        window.add(n, v);
    }
    return window.stable();
}

PeakInfo measurePeak(const WahModel& model, double pot, const MeasureOptions& o) {
    constexpr int padded = 1 << 17;
    ImpulseProbe probe(model, kFs, measureConfig(o), pot, o.q, o.range, kSettle);
    StabilityWindow window(kLength);
    std::vector<std::complex<double>> h((size_t)padded, 0.0);
    PeakInfo pk;
    for (int n = 0; n < kLength; ++n) {
        if ((n & 4095) == 0 && o.cancelled && o.cancelled()) return pk;
        const double v = probe.next();
        if (!std::isfinite(v)) {
            pk.stable = false;
            return pk;
        }
        h[(size_t)n] = v;
        window.add(n, v);
    }
    pk.stable = window.stable();
    fft(h);
    const double binHz = kFs / padded;
    const size_t lo = (size_t)(60.0 / binHz), hi = (size_t)(12e3 / binHz);
    size_t k = lo;
    for (size_t i = lo; i <= hi; ++i)
        if (std::abs(h[i]) > std::abs(h[k])) k = i;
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
