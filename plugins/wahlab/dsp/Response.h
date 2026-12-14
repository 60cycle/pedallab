#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "WahModel.h"

namespace wah {

// How the pedal travel maps to the pot. Every response keeps the model's heel and toe pot
// positions; only the path between them changes.
//   Original   the model's own taper (WahModel::pedalToPot): how the real pedal feels
//   EvenSweep  the resonant peak moves evenly in pitch (log frequency) over the travel
//   Linear     the pot turns evenly with the pedal, no taper
//   FastHeel   like EvenSweep, but more of the sweep near the heel
//   FastToe    like EvenSweep, but more of the sweep near the toe
// The peak-based responses need the model's peakHz table; without one they shape the
// Original mapping instead.
enum class Response { Original, EvenSweep, Linear, FastHeel, FastToe };
inline constexpr int kNumResponses = 5;

inline double pedalToPot(const WahModel& m, Response r, double pedal) {
    const double p = std::clamp(pedal, 0.0, 1.0);
    if (r == Response::Original) return m.pedalToPot(p);
    if (r == Response::Linear) {
        const double t0 = m.pedalToPot(0.0), t1 = m.pedalToPot(1.0);
        return t0 + (t1 - t0) * p;
    }
    const double q = r == Response::FastHeel ? 1.0 - (1.0 - p) * (1.0 - p)
                     : r == Response::FastToe ? p * p
                                              : p;
    auto logPeak = [&m](double u) { return std::log(m.peakHzAt(m.pedalToPot(u))); };
    if (m.peakHz[0] <= 0.0) return m.pedalToPot(q);
    const double f0 = logPeak(0.0), f1 = logPeak(1.0);
    if (std::abs(f1 - f0) < 1e-9) return m.pedalToPot(q);
    // Find the Original pedal position whose peak is at the target pitch (the peak rises,
    // or falls, monotonically from heel to toe), then use its pot position.
    const double target = f0 + (f1 - f0) * q, dir = f1 > f0 ? 1.0 : -1.0;
    double lo = 0.0, hi = 1.0;
    for (int i = 0; i < 40; ++i) {
        const double mid = 0.5 * (lo + hi);
        ((logPeak(mid) - target) * dir < 0.0 ? lo : hi) = mid;
    }
    return m.pedalToPot(0.5 * (lo + hi));
}

// pedalToPot as a table, for the audio thread: build it when the model or response changes,
// then look up every few samples without the search above.
class ResponseCurve {
public:
    void build(const WahModel& m, Response r) {
        for (int i = 0; i < kPoints; ++i) pot[(size_t)i] = pedalToPot(m, r, (double)i / (kPoints - 1));
        model = &m;
        response = r;
    }
    bool matches(const WahModel& m, Response r) const { return model == &m && response == r; }
    double operator()(double pedal) const {
        const double x = std::clamp(pedal, 0.0, 1.0) * (kPoints - 1);
        const int i = std::min(kPoints - 2, (int)x);
        const double f = x - i;
        return pot[(size_t)i] * (1.0 - f) + pot[(size_t)i + 1] * f;
    }

private:
    static constexpr int kPoints = 257;
    std::array<double, kPoints> pot{};
    const WahModel* model = nullptr;
    Response response = Response::Original;
};

}  // namespace wah
