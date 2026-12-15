#include "SweepMeter.h"

#include <algorithm>

void SweepMeter::prepare(double sampleRate) {
    fs = sampleRate;
    n = 0;
    lastRise = -1;
    haveCycle = above = false;
    rate = 0.0;
    shownHz.store(0.0f);
}

void SweepMeter::feed(double v) {
    if (n == 0) cycleLo = cycleHi = swingLo = swingHi = v;
    ++n;
    last = v;
    cycleLo = std::min(cycleLo, v);
    cycleHi = std::max(cycleHi, v);
    if (!haveCycle) {
        swingLo = cycleLo;
        swingHi = cycleHi;
    }
    const double range = swingHi - swingLo;
    if (range < 1e-6) return;
    const double mid = 0.5 * (swingLo + swingHi), hysteresis = 0.1 * range;
    if (!above && v > mid + hysteresis) {
        above = true;
        if (lastRise >= 0) {
            rate = fs / (double)(n - lastRise);
            swingLo = cycleLo;
            swingHi = cycleHi;
            haveCycle = true;
        }
        lastRise = n;
        cycleLo = cycleHi = v;
    } else if (above && v < mid - hysteresis) {
        above = false;
    }
}

void SweepMeter::publish() {
    const double range = swingHi - swingLo;
    shownPosition.store(range > 1e-6 ? (float)std::clamp((last - swingLo) / range, 0.0, 1.0) : 0.5f);
    // A cycle that runs long (the knob turned down) shows the rate it is at most.
    double hz = rate;
    if (lastRise >= 0 && rate > 0.0) hz = std::min(rate, fs / (double)(n - lastRise));
    shownHz.store((float)hz);
}
