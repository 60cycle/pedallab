// Small-signal measurements of a wah model from the engine's impulse response: an engine
// excited by a tiny impulse minus one left at rest, so the output's operating point drops
// out, and any slow settling with it. Used by the plugin's Guts panel and by wahtool.
#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "Wah.h"

namespace wah {

struct PeakInfo {
    double hz = 0.0, q = 0.0;  // peak, and peak / -3 dB bandwidth
    bool stable = true;        // the impulse response dies away
};

// How measurePeak and isStable set up the engine: line source at 96 kHz, these voicing
// controls (stock by default), the extra knob at the model's default.
struct MeasureOptions {
    double q = 0.0, range = 0.0;     // Wah::setVoicing
    std::optional<PartValues> parts;  // the model's own if not set
    // Polled now and then if given: a true return stops early (the result is unusable).
    std::function<bool()> cancelled;
};

// The impulse response (V/V) at pot position t, `length` samples from the DC operating point,
// stock voicing.
std::vector<double> impulseResponse(const WahModel& model, double sampleRate, const WahConfig& config, double pot,
                                    int length);

// Resonant peak and its Q at pot position t, and whether the circuit is stable there.
PeakInfo measurePeak(const WahModel& model, double pot, const MeasureOptions& options = {});

// The impulse response at pot position t dies away (small-signal stable). Cheaper than
// measurePeak: no spectrum.
bool isStable(const WahModel& model, double pot, const MeasureOptions& options = {});

}  // namespace wah
