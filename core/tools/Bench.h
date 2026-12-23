// The CPU benchmark of the labs' offline tools (wahtool, fuzztool, phasetool and comptool bench):
// every model plays the same signal with its controls moving, at the circuit rates of both
// Quality settings. tools/bench.py runs it, keeps the history and draws the report.
//
// Per model and rate it prints one tab-separated line (after a header):
//   lab, model, rate, cpu % of one core, peak % (the slowest block against its real-time
//   budget; a block is a DAW's 64-sample buffer at 48 kHz, 1.33 ms, see blockFor), instructions
//   per sample (mean, and in the busiest block: the count behind the slowest one; empty where
//   the kernel does not count them, see Instructions), Newton iterations per sample (mean, max,
//   busiest block), fallbacks (samples whose Newton solve did not converge,
//   DKCircuit::lastFellBack).
// The times are the best of the runs (the least disturbed by the rest of the machine). The
// instructions, iterations and fallbacks are counts: the same on any machine for the same build,
// which is what bench.py keeps; --check compares the iterations and fallbacks.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#if defined(__linux__)
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "Loudness.h"

namespace bench {

// The instructions this thread retires in user space, from the CPU's counter (Linux perf events).
// Not valid elsewhere, nor where the kernel refuses: kernel.perf_event_paranoid above 2, or a
// virtual machine without the counter.
class Instructions {
public:
    Instructions() {
#if defined(__linux__)
        perf_event_attr a{};
        a.type = PERF_TYPE_HARDWARE;
        a.size = sizeof a;
        a.config = PERF_COUNT_HW_INSTRUCTIONS;
        a.exclude_kernel = 1;
        a.exclude_hv = 1;
        fd = (int)syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
#endif
    }
    ~Instructions() {
#if defined(__linux__)
        if (fd >= 0) close(fd);
#endif
    }
    Instructions(const Instructions&) = delete;
    Instructions& operator=(const Instructions&) = delete;
    bool valid() const { return fd >= 0; }
    long long count() const {
        long long v = 0;
#if defined(__linux__)
        if (fd >= 0 && ::read(fd, &v, sizeof v) != (ssize_t)sizeof v) v = 0;
#endif
        return v;
    }

private:
    int fd = -1;
};

// The circuit samples in one block: what a DAW's 64-sample buffer at 48 kHz becomes oversampled.
inline int blockFor(double fs) { return (int)std::lround(64.0 * fs / 48000.0); }
inline constexpr double kRates[] = {96000.0, 192000.0};  // the circuit at Quality Normal, High

// What every model plays: 3 s of a plucked riff at 0.3 V peak (a single coil played
// normally), then 1 s of it at 1.5 V (dug in hard, a hot humbucker): the transients that
// make the solver work hardest.
inline std::vector<double> signal(double fs) {
    const std::vector<double> riff = lufs::guitarRiff(fs);
    const size_t soft = (size_t)(3.0 * fs), hard = (size_t)(1.0 * fs);
    std::vector<double> x(soft + hard);
    for (size_t k = 0; k < soft; ++k) x[k] = 0.3 * riff[k];
    for (size_t k = 0; k < hard; ++k) x[soft + k] = 1.5 * riff[k];
    return x;
}

// A control's position at time t (s), 0..1: a 0.5 Hz sweep, control k a quarter cycle on from
// control k - 1. The tools set every control (knobs, the wah's pedal) once a block.
inline double sweep(double t, int k) {
    return 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * (0.5 * t + 0.25 * k));
}

// iter: Newton steps per sample (all of them, the chord method's included); full: those that
// built and factored the step's matrix (DKCircuit::lastFactorizations), the costly ones.
struct Result {
    double cpuPct = 0, peakPct = 0, iterMean = 0, iterPeak = 0, fullMean = 0, fullPeak = 0;
    double instr = -1, instrPeak = -1;  // -1: not counted
    int iterMax = 0;
    long fallbacks = 0;
};

// make(): a new engine prepared at fs, with
//   double process(double vin), void move(double seconds) (sets the controls),
//   int iterations(), int factorizations() and bool fellBack() (of the last sample).
template <class Make>
Result run(Make make, double fs, int runs) {
    using Clock = std::chrono::steady_clock;
    const std::vector<double> x = signal(fs);
    const int block = blockFor(fs);
    const double blockBudget = block / fs;
    Result r;
    r.cpuPct = r.peakPct = std::numeric_limits<double>::infinity();
    for (int run = 0; run < std::max(1, runs); ++run) {
        auto e = make();
        long iters = 0, fallbacks = 0, busiest = 0, fulls = 0, busiestFull = 0;
        int iterMax = 0;
        double sink = 0, slowest = 0;
        const auto start = Clock::now();
        for (size_t b = 0; b < x.size(); b += (size_t)block) {
            const auto t0 = Clock::now();
            e.move((double)b / fs);
            const size_t end = std::min(x.size(), b + (size_t)block);
            const long before = iters, fullBefore = fulls;
            for (size_t k = b; k < end; ++k) {
                sink += e.process(x[k]);
                const int it = e.iterations();
                iters += it;
                iterMax = std::max(iterMax, it);
                fulls += e.factorizations();
                fallbacks += e.fellBack();
            }
            slowest = std::max(slowest, std::chrono::duration<double>(Clock::now() - t0).count());
            busiest = std::max(busiest, iters - before);
            busiestFull = std::max(busiestFull, fulls - fullBefore);
        }
        const double secs = std::chrono::duration<double>(Clock::now() - start).count();
        if (!std::isfinite(sink)) std::fprintf(stderr, "warning: the output is not finite\n");
        r.cpuPct = std::min(r.cpuPct, 100.0 * secs * fs / (double)x.size());
        r.peakPct = std::min(r.peakPct, 100.0 * slowest / blockBudget);
        r.iterMean = (double)iters / (double)x.size();
        r.iterMax = iterMax;
        r.iterPeak = (double)busiest / (double)block;
        r.fullMean = (double)fulls / (double)x.size();
        r.fullPeak = (double)busiestFull / (double)block;
        r.fallbacks = fallbacks;
    }
    // The instructions in one more pass, untimed, so that reading the counter around every block
    // does not slow the timed ones.
    const Instructions counter;
    if (counter.valid()) {
        auto e = make();
        long long total = 0, busiest = 0;
        double sink = 0;
        for (size_t b = 0; b < x.size(); b += (size_t)block) {
            const long long c0 = counter.count();
            e.move((double)b / fs);
            const size_t end = std::min(x.size(), b + (size_t)block);
            for (size_t k = b; k < end; ++k) sink += e.process(x[k]);
            const long long n = counter.count() - c0;
            total += n;
            busiest = std::max(busiest, n);
        }
        if (std::isfinite(sink)) {
            r.instr = (double)total / (double)x.size();
            r.instrPeak = (double)busiest / (double)block;
        }
    }
    return r;
}

inline void header() {
    std::printf("lab\tmodel\trate\tcpu_pct\tpeak_pct\tinstr\tinstr_peak\titer_mean\titer_max\titer_peak\tfull_mean\t"
                "full_peak\tfallbacks\n");
}

inline void print(const char* lab, const char* model, double fs, const Result& r) {
    std::printf("%s\t%s\t%.0f\t%.2f\t%.1f\t", lab, model, fs, r.cpuPct, r.peakPct);
    if (r.instr >= 0) std::printf("%.0f\t%.0f\t", r.instr, r.instrPeak);
    else std::printf("\t\t");
    std::printf("%.4f\t%d\t%.2f\t%.4f\t%.2f\t%ld\n", r.iterMean, r.iterMax, r.iterPeak, r.fullMean, r.fullPeak,
                r.fallbacks);
    std::fflush(stdout);
}

// A tool's bench command: the header, then every model of `all` (or only `only`) at both rates.
// make(model, fs): the engine as run() takes it.
template <class Model, class Make>
int runModels(const char* lab, std::span<const Model* const> all, const Model* only, Make make, int runs) {
    header();
    for (const Model* m : all) {
        if (only != nullptr && m != only) continue;
        for (const double fs : kRates) print(lab, m->id, fs, run([&] { return make(*m, fs); }, fs, runs));
    }
    return 0;
}

}  // namespace bench
