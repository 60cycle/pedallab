// Small-signal resonant peak of a wah model, from the engine's impulse response: what the
// plugin's dev panel shows while a model is dialed in (wahtool has its own, slower, version).
#pragma once

#include <functional>

#include "Wah.h"

namespace wah {

struct PeakInfo {
    double hz = 0.0, q = 0.0;  // peak, and peak / -3 dB bandwidth
    bool stable = true;        // the impulse response dies away
};

// Line source, stock voicing (Q and Range 0), extra knob at the model's default, at 96 kHz.
// `cancelled`, if given, is polled now and then: a true return stops early (result unusable).
PeakInfo measurePeak(const WahModel& model, const PartValues& parts, double pot,
                     const std::function<bool()>& cancelled = {});

}  // namespace wah
