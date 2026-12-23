// The labs' offline tools' tran command (wahtool, fuzztool, phasetool, comptool): a sine into an engine from
// its DC operating point. Writes time, input and output per sample to a CSV (t,vin,vout, 9
// decimals: what the labs' reference/compare.py read) and prints the Newton iterations per
// sample, mean and max. The amplitude may change with time (comptool's, for the release).
#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdio>
#include <numbers>

#include "Args.h"

namespace tools {

// process(vin): the engine's output; iterations(): the last sample's Newton iterations; amp(t): the
// sine's amplitude at t seconds.
template <class Process, class Iterations, class Amplitude>
    requires std::invocable<Amplitude, double>
int sineTransient(Process process, Iterations iterations, double fs, double freq, Amplitude amp, double secs,
                  const char* path) {
    FILE* fh = args::output(path);
    std::fprintf(fh, "t,vin,vout\n");
    const int n = (int)(secs * fs);
    int maxIt = 0;
    long sumIt = 0;
    for (int k = 0; k < n; ++k) {
        const double t = k / fs;
        const double vin = amp(t) * std::sin(2.0 * std::numbers::pi * freq * t);
        std::fprintf(fh, "%.9f,%.9f,%.9f\n", t, vin, process(vin));
        const int it = iterations();
        maxIt = std::max(maxIt, it);
        sumIt += it;
    }
    args::close(fh, path);
    std::printf("Newton iterations per sample: mean %.2f, max %d\n", (double)sumIt / n, maxIt);
    return 0;
}

// The same at one amplitude.
template <class Process, class Iterations>
int sineTransient(Process process, Iterations iterations, double fs, double freq, double amp, double secs,
                  const char* path) {
    return sineTransient(process, iterations, fs, freq, [amp](double) { return amp; }, secs, path);
}

}  // namespace tools
