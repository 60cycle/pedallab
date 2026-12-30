// Offline checks of the echo DSP against the SPICE reference and the data sheets, and renders to
// listen to.
//
//   echotool [--model <id>] <command> ...      (default model: the first in echotool models)
//
//   models
//       Lists the model ids and their knobs.
//   op
//       DC operating points (line source, knobs at their starting rotations): the bias probes,
//       then every circuit's nodes.
//   tran <line|single|humbucker> <fs> <pots> <freq> <amp> <seconds> <out.csv> [chips volts hz] [nocomp]
//       The circuits alone, as SPICE has them: the chips' outputs held at rest, or with [chips
//       volts hz] a sine about it, whatever goes into them. A sine input from the DC operating
//       point; writes time, vin, vout and the chips' input pins. <pots>: the pots' positions t,
//       comma-separated, by role: as many as the model has knobs (echotool models). A tape counts as
//       one chip: its output the play head's voltage, its input the record head's current, as volts
//       on the winding's resistance.
//   lfo <depth pot> <up|down> <seconds> <out.csv>
//       The LFO's voltage into the clock, from its start.
//   clock
//       The delay over TIME, and the period of the clock that makes it.
//   chip
//       An MN3005 at 15 V against its data sheet's curves: distortion, response, transfer.
//   tape
//       The Echoplex's tape between its heads against Nortronics' figures: level, treble, headroom;
//       and how far its speed strays.
//   response <pots> <amp>
//       From the input jack to the chips' input pins and to the first repeat at the output, by
//       frequency, a sine of <amp> V peak: what the calibration sheets measure.
//   repeats [hz] [time]
//       How much each repeat of a short tone (400 Hz, 0.1 V peak, TIME at 0.4) is quieter than the
//       last, over REPEATS, and EchoModel::fade beside it. At the frequency where it is least
//       so, the pedal takes off.
//   render <in.wav> <out.wav> <line|single|humbucker> <knobs> [up|down] [volts] [oversampling]
//       A DI recording through the model. <knobs>: rotations 0..1, comma-separated. [volts]:
//       input volts at digital full scale (default 1, a hot single coil). [oversampling]: factor
//       (default 2). Writes 32-bit float, the circuit's volts as samples (full scale = 1 V).
//   loudness [peak volts]
//       For every model at its starting knobs: loudness of a plucked-guitar riff (single coil,
//       DI-compensated, 0.25 V peak by default), K-weighted (ITU-R BS.1770), against the dry
//       signal, run as the plugin runs it at High quality; the trim that would match the model to
//       the first, its levelTrimDb and the difference left with it.
//   bench [runs]
//       CPU cost and Newton iterations of every model (or --model's) at both Quality rates,
//       the knobs sweeping (core/tools/Bench.h; tools/bench.py runs it).
#include <cmath>
#include <cstdio>
#include <complex>
#include <numbers>
#include <string>
#include <vector>

#include "Args.h"
#include "Bench.h"
#include "Echo.h"
#include "Loudness.h"
#include "Wav.h"
#include "models/Models.h"

using namespace echo;

namespace {
constexpr double kTwoPi = 2.0 * std::numbers::pi;
const EchoModel* gModel = nullptr;
using Knobs = std::array<double, kMaxKnobs>;

// A value per knob the model has, by role.
Knobs parseKnobs(const std::string& s) {
    const std::vector<double> v = args::list(s);
    size_t wanted = 0;
    for (const KnobSpec& k : gModel->knobs) wanted += k.name != nullptr;
    if (v.size() != wanted) {
        std::fprintf(stderr, "%s has %zu knobs:", gModel->id, wanted);
        for (const KnobSpec& k : gModel->knobs)
            if (k.name != nullptr) std::fprintf(stderr, " %s", k.name);
        std::fprintf(stderr, "\n");
        std::exit(2);
    }
    Knobs t{};
    size_t next = 0;
    for (size_t k = 0; k < t.size(); ++k)
        if (gModel->hasKnob((int)k)) t[k] = v[next++];
    return t;
}

int modeOf(const std::string& s) {
    if (s == "up" || s == "down") return s == "down" ? 1 : 0;
    std::fprintf(stderr, "the switch is up or down, not %s\n", s.c_str());
    std::exit(2);
}

// The amplitude of `hz` in y[from..], over whole periods.
double toneAt(const std::vector<double>& y, size_t from, double hz, double fs) {
    const double periods = std::floor((double)(y.size() - from) * hz / fs);
    const size_t n = (size_t)std::lround(periods * fs / hz);
    std::complex<double> sum = 0.0;
    for (size_t k = 0; k < n; ++k) {
        const double w = 0.5 - 0.5 * std::cos(kTwoPi * (double)k / (double)n);
        sum += 2.0 * w * y[from + k] * std::polar(1.0, -kTwoPi * hz * (double)k / fs);
    }
    return 2.0 * std::abs(sum) / (double)n;
}

int tran(const std::string& source, double fs, const std::string& pots, double freq, double amp, double secs,
         const char* path, double chipVolts, double chipHz, bool comp) {
    Echo e;
    e.setPositions(parseKnobs(pots));
    e.prepare(*gModel, fs, {.source = args::source(source), .diCompensation = comp});
    FILE* fh = args::output(path);
    std::fprintf(fh, "t,vin,vout,chip1,chip2\n");
    const int n = (int)(secs * fs);
    int maxIt = 0;
    long sumIt = 0;
    for (int k = 0; k < n; ++k) {
        const double t = k / fs, w = kTwoPi * t;
        std::array<double, kMaxChips> volts{};
        for (int c = 0; c < e.numChips(); ++c) volts[(size_t)c] = e.chipRest(c) + chipVolts * std::sin(w * chipHz);
        e.holdChips(volts);
        const double vin = amp * std::sin(w * freq);
        const double out = e.process(vin);
        std::fprintf(fh, "%.9f,%.9f,%.9f,%.9f,%.9f\n", t, vin, out, e.chipIn(0), e.numChips() > 1 ? e.chipIn(1) : 0.0);
        maxIt = std::max(maxIt, e.lastIterations());
        sumIt += e.lastIterations();
    }
    args::close(fh, path);
    std::printf("Newton iterations per sample: mean %.2f, max %d\n", (double)sumIt / n, maxIt);
    return 0;
}

int op() {
    Echo e;
    e.prepare(*gModel, 96000, {.source = Source::Line});
    for (const BiasPoint& b : e.bias())
        if (b.name != nullptr) std::printf("%-20s %8.3f V\n", b.name, b.volts);
    for (int k = 0; k < e.numChips(); ++k) std::printf("chip %d: output at rest %.3f V\n", k + 1, e.chipRest(k));
    for (int c = 0; c < e.numCircuits(); ++c) {
        const auto& v = e.circuit(c).dcNodeVoltages();
        std::printf("circuit %d:", c);
        for (size_t k = 1; k < v.size(); ++k) std::printf(" %.4f", v[k]);
        std::printf("\n");
    }
    return 0;
}

int lfo(double depth, int mode, double secs, const char* path) {
    if (gModel->buildLfo == nullptr) { std::fprintf(stderr, "%s has no LFO\n", gModel->id); return 1; }
    const double fs = 48000.0;
    Echo e;
    Positions p = positionsFor(*gModel, startRotations(gModel->knobs));
    p[kDepth] = depth;
    e.setPositions(p);
    e.setMode(mode);
    e.prepare(*gModel, fs, {.source = Source::Line});
    FILE* fh = args::output(path);
    std::fprintf(fh, "t,volts\n");
    for (int k = 0; k < (int)(secs * fs); ++k) {
        e.process(0.0);
        if (k % 8 == 0) std::fprintf(fh, "%.9f,%.9f\n", k / fs, e.sweepVolts());
    }
    args::close(fh, path);
    return 0;
}

int clocks() {
    const PartValues parts = gModel->defaultParts();
    std::printf("%6s %12s %10s\n", "TIME", "period us", "delay ms");
    for (int k = 0; k <= 10; ++k) {
        const double t = gModel->knobs[kTime].toPot(k / 10.0);
        if (gModel->clock == nullptr) { std::printf("%6d %12s %10.1f\n", k, "tape", 1e3 * gModel->slide(t, parts)); continue; }
        const double f = gModel->clock(t, 0.0, parts);
        std::printf("%6d %12.2f %10.1f\n", k, 1e6 / f, 1e3 * gModel->stages / (2.0 * f));
    }
    return 0;
}

// Total harmonic distortion of `y` from `from` on, a sine of hz: harmonics 2 to 9, to its first.
double thd(const std::vector<double>& y, size_t from, double hz, double fs) {
    double sum = 0.0;
    for (int h = 2; h <= 9; ++h) sum += std::pow(toneAt(y, from, h * hz, fs), 2.0);
    return std::sqrt(sum) / toneAt(y, from, hz, fs);
}

int chip() {
    const double fs = 192000.0;
    const BbdParams p = mn3005(15.0);
    const auto run = [&](double clock, double hz, double peak, double bias) {
        BucketBrigade b;
        b.prepare(p, fs, bias);
        std::vector<double> y((size_t)(fs * (p.stages / (2.0 * clock) + 0.35)));
        for (size_t k = 0; k < y.size(); ++k) {
            y[k] = b.output() - p.rest;
            b.process(bias + peak * std::sin(kTwoPi * hz * (double)k / fs), clock);
        }
        return y;
    };
    const size_t tail = (size_t)(0.25 * fs);
    std::printf("MN3005 at 15 V, against its data sheet\ndistortion at 40 kHz, 1 kHz:\n");
    for (const auto& [rms, sheet] : {std::pair{0.45, 0.18}, {1.0, 0.31}, {1.6, 0.65}, {1.85, 2.5}}) {
        const auto y = run(40e3, 1000.0, rms * std::numbers::sqrt2, p.centre);
        std::printf("  %.2f V RMS: %5.2f %%   (sheet %.2f)\n", rms, 100.0 * thd(y, y.size() - tail, 1000.0, fs), sheet);
    }
    std::printf("response at 0.775 V RMS, dB against 200 Hz:\n");
    for (const auto& [clock, hz, sheet] : {std::tuple{10e3, 1000.0, -0.4}, {10e3, 2100.0, -1.2}, {10e3, 3000.0, -2.2},
                                           {10e3, 4500.0, -4.0}, {40e3, 4000.0, -0.4}, {40e3, 10e3, -1.9}}) {
        const auto a = run(clock, 200.0, 1.096, p.centre), b = run(clock, hz, 1.096, p.centre);
        std::printf("  clock %.0f kHz, %5.0f Hz: %5.2f   (sheet %.1f)\n", clock / 1e3, hz,
                    20.0 * std::log10(toneAt(b, b.size() - tail, hz, fs) / toneAt(a, a.size() - tail, 200.0, fs)), sheet);
    }
    BucketBrigade b;
    b.prepare(p, fs, p.centre);
    std::printf("transfer, both ends of the chip's supply at 0 and 15 V (V out for V in):\n ");
    for (double v = 3.0; v <= 11.5; v += 1.0) std::printf(" %.0f:%.2f", v, b.transfer(v));
    std::printf("\n");
    return 0;
}

int tape() {
    const double fs = 96000.0;
    const TapeParams p;
    const auto run = [&](double hz, double rms) {  // at the speed Nortronics measured at
        TapeParams at = p;
        at.speed = p.measured;
        Tape t;
        t.prepare(at, fs, 0.1, 0.6);
        t.setWear(0.0);
        std::vector<double> y((size_t)(0.5 * fs));
        for (size_t k = 0; k < y.size(); ++k) {
            y[k] = t.output();
            t.process(rms * std::numbers::sqrt2 * std::sin(kTwoPi * hz * (double)k / fs));
        }
        return y;
    };
    const size_t from = (size_t)(0.2 * fs);
    const auto level = [&](double hz, double rms) { return toneAt(run(hz, rms), from, hz, fs) / std::numbers::sqrt2; };
    const double played = level(1000.0, p.amps);
    std::printf("The tape and its heads at 7.5 ips, against Nortronics' specifications\n");
    std::printf("  1 kHz, %.0f uA RMS recorded: %.2f mV RMS   (3.4)\n", 1e6 * p.amps, 1e3 * played);
    std::printf("  10 kHz against 1 kHz:       %.1f dB   (-3)\n", 20.0 * std::log10(level(10e3, p.amps) / played));
    double most = 0.0;
    for (double rms = p.amps; rms < 0.05; rms *= 1.3) most = std::max(most, level(1000.0, rms));
    std::printf("  the most it gives at 1 kHz: %.1f dB over that   (12)\n", 20.0 * std::log10(most / played));
    std::printf("  distortion at that level:   %.1f %%\n", 100.0 * thd(run(1000.0, p.amps), from, 1000.0, fs));
    Tape t;
    t.prepare(p, fs, 0.1, 0.6);
    t.setWear(1.0);
    double sum = 0.0;
    const int n = (int)(20.0 * fs);
    for (int k = 0; k < n; ++k) {
        t.process(0.0);
        sum += std::pow(t.speedNow() - 1.0, 2.0);
    }
    std::printf("wow and flutter, DEPTH at 5:  %.2f %% RMS   (Maestro: less than 0.3)\n", 100.0 * std::sqrt(sum / n));
    return 0;
}

int response(const std::string& pots, double amp) {
    const double fs = 96000.0;
    std::printf("%8s %14s %14s %14s   (V peak to peak, %.3f V peak in)\n", "Hz", "chip 1 in", "chip 2 in", "first repeat", amp);
    for (const double hz : {60.0, 120.0, 250.0, 500.0, 900.0, 1500.0, 2000.0, 2500.0, 3000.0, 3800.0, 5000.0, 7000.0}) {
        Echo e;
        e.setPositions(parseKnobs(pots));
        e.prepare(*gModel, fs, {.source = Source::Line});
        // the repeat alone: what is left of the output with the line held still in a second run
        Echo still = e;
        std::array<double, kMaxChips> rest{};
        for (int c = 0; c < e.numChips(); ++c) rest[(size_t)c] = e.chipRest(c);
        still.holdChips(rest);
        const int lead = (int)(e.delaySeconds() * fs), n = (int)(0.3 * fs);
        std::vector<double> in1, in2, wet;
        for (int k = 0; k < 2 * lead; ++k) {
            const double v = amp * std::sin(kTwoPi * hz * k / fs), y = e.process(v) - still.process(v);
            // each before the next repeat gets there
            if (k >= lead - std::min(lead / 2, n) && k < lead) in1.push_back(e.chipIn(0));
            if (k >= 3 * lead / 2) { wet.push_back(y); in2.push_back(e.chipIn(1)); }
        }
        std::printf("%8.0f %14.3f %14.3f %14.3f\n", hz, 2.0 * toneAt(in1, 0, hz, fs),
                    e.numChips() > 1 ? 2.0 * toneAt(in2, 0, hz, fs) : 0.0, 2.0 * toneAt(wet, 0, hz, fs));
    }
    return 0;
}

int repeats(double hz, double time) {
    const double fs = 96000.0, amp = 0.1, burst = 0.04;
    std::printf("repeats of a %.0f ms, %.0f Hz tone of %.2f V peak, each against the last, dB\n", 1e3 * burst, hz, amp);
    std::printf("%8s %8s %8s   2nd/1st 3rd/2nd ...\n", "REPEATS", "pot", "fade");
    for (int r = 0; r <= 10; ++r) {
        Echo e;
        Knobs knobs = startRotations(gModel->knobs);
        knobs[kRepeats] = r / 10.0;
        knobs[kTime] = time;
        knobs[kDepth] = 0.0;
        knobs[kMix] = 1.0;
        e.setPositions(positionsFor(*gModel, knobs));
        e.prepare(*gModel, fs, {.source = Source::Line});
        const double t = gModel->knobs[kRepeats].toPot(r / 10.0), d = e.delaySeconds();
        std::array<double, 7> level{};
        for (int k = 0; k < (int)((double)(level.size() + 1) * d * fs); ++k) {
            const double at = k / fs;
            const double w = at < burst ? 0.5 - 0.5 * std::cos(kTwoPi * at / burst) : 0.0;
            const double y = e.process(amp * w * std::sin(kTwoPi * hz * at));
            const int n = (int)(at / d);
            if (n >= 1 && n <= (int)level.size()) level[(size_t)n - 1] += y * y;
        }
        std::printf("%8d %8.3f %8.2f  ", r, t, 20.0 * std::log10(std::max(gModel->fade(t), 1e-6)));
        for (size_t n = 1; n < level.size(); ++n) std::printf(" %7.2f", 10.0 * std::log10(level[n] / level[n - 1] + 1e-12));
        std::printf("\n");
    }
    return 0;
}

// The echo for core/tools/Bench.h.
struct BenchEcho {
    Echo e;
    double process(double vin) { return e.process(vin); }
    void move(double t) {
        Knobs k{};
        for (int i = 0; i < kMaxKnobs; ++i) k[(size_t)i] = bench::sweep(t, i);
        e.setControls(k);
    }
    int iterations() const { return e.lastIterations(); }
    int factorizations() const { return e.lastFactorizations(); }
    bool fellBack() const { return e.lastFellBack(); }
};

int benchmark(int runs, bool every) {
    const auto make = [](const EchoModel& m, double fs) {
        BenchEcho b;
        b.e.prepare(m, fs, {.source = Source::SingleCoil});
        return b;
    };
    return bench::runModels("echolab", models::all(), every ? nullptr : gModel, make, runs);
}

int loudness(double peakVolts) {
    const int factor = 2;
    const lufs::Reference ref(48000, peakVolts);
    std::printf("plucked riff, single coil (DI-compensated), %.2f V peak, knobs at their start, K-weighted, dB "
                "relative to the dry signal\n", peakVolts);
    std::printf("%-15s %8s   %s\n", "model", "dB", "trim to the first  (now, after now)");
    double first = 0.0;
    for (const EchoModel* m : models::all()) {
        Echo e;
        e.prepare(*m, ref.fs * factor, {.source = Source::SingleCoil});
        for (int n = 0; n < (int)(0.2 * ref.fs * factor); ++n) e.process(0.0);
        const double level = ref.levelDb(wav::oversampled(ref.riff, factor, 1.0, [&e](double v) { return e.process(v); }));
        if (m == models::all()[0]) first = level + m->levelTrimDb;
        std::printf("%-15s %8.2f   %+5.1f  (%+5.1f, %+5.1f)\n", m->id, level, first - level, m->levelTrimDb,
                    level + m->levelTrimDb - first);
        std::fflush(stdout);
    }
    return 0;
}

int render(const char* in, const char* out, const std::string& source, const std::string& knobs, int mode, double volts,
           int factor) {
    std::vector<double> x;
    double fs = 0;
    if (!wav::read(in, x, fs)) { std::fprintf(stderr, "cannot read %s (PCM or float WAV)\n", in); return 1; }
    factor = std::max(1, factor);
    Echo e;
    e.setPositions(positionsFor(*gModel, parseKnobs(knobs)));
    e.setMode(mode);
    e.prepare(*gModel, fs * factor, {.source = args::source(source)});
    const std::vector<double> result = wav::oversampled(x, factor, volts, [&e](double v) { return e.process(v); });
    double peak = 0;
    for (const double v : result) peak = std::max(peak, std::abs(v));
    std::printf("%zu samples at %.0f Hz (circuit at %.0f Hz), output peak %.3f V\n", x.size(), fs, fs * factor, peak);
    if (wav::write(out, result, fs)) return 0;
    std::fprintf(stderr, "cannot write %s\n", out);
    return 1;
}
}  // namespace

int main(int argc, char** argv) {
    bool modelGiven = false;
    gModel = args::model(argc, argv, models::all(), "echotool", modelGiven);
    if (argc < 2) { std::fprintf(stderr, "usage: see the top of tools/echotool.cpp\n"); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "models") {
        for (const EchoModel* m : models::all()) {
            std::printf("%s\t%s\t", m->id, m->name);
            const char* sep = "";
            for (const KnobSpec& k : m->knobs)
                if (k.name != nullptr) { std::printf("%s%s", sep, k.name); sep = ","; }
            std::printf("\n");
        }
        return 0;
    }
    const bool nocomp = args::takeLast(argc, argv, "nocomp");
    if (cmd == "tran" && argc >= 9) {
        const bool chips = argc >= 12 && std::string(argv[9]) == "chips";
        return tran(argv[2], std::atof(argv[3]), argv[4], std::atof(argv[5]), std::atof(argv[6]), std::atof(argv[7]),
                    argv[8], chips ? std::atof(argv[10]) : 0.0, chips ? std::atof(argv[11]) : 0.0, !nocomp);
    }
    if (cmd == "lfo" && argc >= 6) return lfo(std::atof(argv[2]), modeOf(argv[3]), std::atof(argv[4]), argv[5]);
    if (cmd == "clock") return clocks();
    if (cmd == "chip") return chip();
    if (cmd == "tape") return tape();
    if (cmd == "response" && argc >= 4) return response(argv[2], std::atof(argv[3]));
    if (cmd == "repeats") return repeats(argc >= 3 ? std::atof(argv[2]) : 400.0, argc >= 4 ? std::atof(argv[3]) : 0.4);
    if (cmd == "render" && argc >= 6)
        return render(argv[2], argv[3], argv[4], argv[5], argc >= 7 ? modeOf(argv[6]) : 0,
                      argc >= 8 ? std::atof(argv[7]) : 1.0, argc >= 9 ? std::atoi(argv[8]) : 2);
    if (cmd == "bench") return benchmark(argc >= 3 ? std::atoi(argv[2]) : 5, !modelGiven);
    if (cmd == "op") return op();
    if (cmd == "loudness") return loudness(argc >= 3 ? std::atof(argv[2]) : 0.25);
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
