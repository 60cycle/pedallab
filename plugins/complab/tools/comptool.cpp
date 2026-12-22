// Offline checks of the compressor DSP against the SPICE reference, and renders to listen to.
//
//   comptool [--model <id>] <command> ...      (default model: the first in comptool models)
//
//   models
//       Lists the model ids and their knobs.
//   op
//       DC operating point (line source, knobs at their starting rotations): the bias probes,
//       then every node.
//   tran <line|single|humbucker> <fs> <pots> <freq> <amp> <seconds> <out.csv> [amp2 at] [nocomp]
//       Sine input from the DC operating point; writes time, vin, vout. <pots>: the pots'
//       positions t, comma-separated, volume then sustain (as many as the model has knobs).
//       [amp2 at]: the amplitude from `at` seconds on, for the release.
//   curve [knobs]
//       The static curve: output level (dBV) and gain reduction against input level (1 kHz, line
//       source, settled), at these rotations (comma-separated; the model's start by default).
//   times [knobs]
//       Attack and release: a 1 kHz tone stepped from -40 to -10 dBV and back, how long the output
//       takes to come within 1 dB of where it settles.
//   render <in.wav> <out.wav> <line|single|humbucker> <knobs> [volts] [oversampling]
//       A DI recording through the model. <knobs>: rotations 0..1, comma-separated. [volts]: input
//       volts at digital full scale (default 1, a hot single coil). [oversampling]: factor (default
//       4). Writes 32-bit float, the circuit's volts as samples (full scale = 1 V).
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
#include <string>
#include <vector>

#include "Args.h"
#include "Bench.h"
#include "Comp.h"
#include "Loudness.h"
#include "Transient.h"
#include "Wav.h"
#include "models/Models.h"

using namespace comp;

namespace {
const CompModel* gModel = nullptr;
using Knobs = std::array<double, kMaxKnobs>;

int numKnobs() {
    int n = 0;
    for (const KnobSpec& k : gModel->knobs) n += k.name != nullptr;
    return n;
}

// A value per knob the model has, by role.
Knobs parseKnobs(const std::string& s) {
    const std::vector<double> v = args::list(s);
    if ((int)v.size() != numKnobs()) {
        std::fprintf(stderr, "%s has %d knobs:", gModel->id, numKnobs());
        for (const KnobSpec& k : gModel->knobs)
            if (k.name != nullptr) std::fprintf(stderr, " %s", k.name);
        std::fprintf(stderr, "\n");
        std::exit(2);
    }
    Knobs t{};
    size_t next = 0;
    for (size_t k = 0; k < t.size(); ++k)
        if (gModel->knobs[k].name != nullptr) t[k] = v[next++];
    return t;
}

int tran(const std::string& source, double fs, const std::string& pots, double freq, double amp, double secs,
         const char* path, double amp2, double at, bool comp) {
    Comp c;
    c.setPositions(parseKnobs(pots));
    c.prepare(*gModel, fs, {.source = args::source(source), .diCompensation = comp});
    const auto level = [=](double t) { return t < at ? amp : amp2; };
    return tools::sineTransient([&c](double v) { return c.process(v); }, [&c] { return c.circuit().lastIterations(); },
                                fs, freq, level, secs, path);
}

int op() {
    Comp c;
    c.prepare(*gModel, 96000, {.source = Source::Line});
    for (const BiasPoint& b : c.bias())
        if (b.name != nullptr) std::printf("%-8s %.4f V\n", b.name, b.volts);
    const auto& v = c.circuit().dcNodeVoltages();
    for (size_t k = 1; k < v.size(); ++k) std::printf("node %zu: %.4f V\n", k, v[k]);
    return 0;
}

constexpr double kToneFs = 96000.0, kToneHz = 1000.0;

// A tone played from sample `n` on, for `secs`: the peak of each 1 ms period of it, as gain.
struct Tone {
    Comp& c;
    long n = 0;
    std::vector<double> play(double amp, double secs) {
        const int period = (int)(kToneFs / kToneHz);
        std::vector<double> peaks;
        for (int p = 0; p < (int)(secs * kToneHz); ++p) {
            double lo = 0.0, hi = 0.0;
            for (int s = 0; s < period; ++s, ++n) {
                const double y = c.process(amp * std::sin(2.0 * std::numbers::pi * kToneHz * (double)n / kToneFs));
                lo = s == 0 ? y : std::min(lo, y);
                hi = s == 0 ? y : std::max(hi, y);
            }
            peaks.push_back(0.5 * (hi - lo));
        }
        return peaks;
    }
};

Comp toneEngine(const char* knobs) {
    Comp c;
    c.setPositions(positionsFor(*gModel, knobs != nullptr ? parseKnobs(knobs) : startRotations(gModel->knobs)));
    c.prepare(*gModel, kToneFs, {.source = Source::Line});
    return c;
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-9)); }

int curve(const char* knobs) {
    std::printf("%s, 1 kHz, settled\n%8s %8s %8s %10s\n", gModel->name, "in dBV", "out dBV", "gain dB", "reduction");
    const Comp rest = toneEngine(knobs);
    for (int in = -70; in <= 0; in += 5) {
        Comp c = rest;
        Tone tone{c};
        const double out = db(tone.play(std::pow(10.0, in / 20.0), 4.0).back());
        std::printf("%8d %8.1f %8.1f %10.1f\n", in, out, out - in, c.reductionDb());
    }
    return 0;
}

// How long until the level is within 1 dB of where it ends, for good.
double settled(const std::vector<double>& peaks) {
    size_t last = 0;
    for (size_t i = 0; i < peaks.size(); ++i)
        if (std::abs(db(peaks[i]) - db(peaks.back())) > 1.0) last = i + 1;
    return (double)last;  // ms: a peak per period of 1 kHz
}

int times(const char* knobs) {
    Comp c = toneEngine(knobs);
    Tone tone{c};
    const double soft = 0.01, loud = 0.316;
    tone.play(soft, 6.0);
    const double attack = settled(tone.play(loud, 3.0)), release = settled(tone.play(soft, 8.0));
    std::printf("%-10s attack %4.0f ms, release %5.0f ms (-40 to -10 dBV and back, to within 1 dB)\n", gModel->id,
                attack, release);
    return 0;
}

// The compressor for core/tools/Bench.h.
struct BenchComp {
    Comp c;
    double process(double vin) { return c.process(vin); }
    void move(double t) {
        Knobs r{};
        for (int k = 0; k < kMaxKnobs; ++k) r[(size_t)k] = bench::sweep(t, k);
        c.setControls(r);
    }
    int iterations() const { return c.circuit().lastIterations(); }
    int factorizations() const { return c.circuit().lastFactorizations(); }
    bool fellBack() const { return c.circuit().lastFellBack(); }
};

int benchmark(int runs, bool every) {
    const auto make = [](const CompModel& m, double fs) {
        BenchComp b;
        b.c.prepare(m, fs, {.source = Source::SingleCoil});
        return b;
    };
    return bench::runModels("complab", models::all(), every ? nullptr : gModel, make, runs);
}

int loudness(double peakVolts) {
    const int factor = 4;
    const lufs::Reference ref(48000, peakVolts);
    std::printf("plucked riff, single coil (DI-compensated), %.2f V peak, knobs at their start, K-weighted, dB "
                "relative to the dry signal\n", peakVolts);
    std::printf("%-15s %8s   %s\n", "model", "dB", "trim to the first  (now, after now)");
    double first = 0.0;
    for (const CompModel* m : models::all()) {
        Comp c;
        c.prepare(*m, ref.fs * factor, {.source = Source::SingleCoil});
        for (int n = 0; n < (int)(0.2 * ref.fs * factor); ++n) c.process(0.0);
        const double level = ref.levelDb(wav::oversampled(ref.riff, factor, 1.0, [&c](double v) { return c.process(v); }));
        if (m == models::all()[0]) first = level + m->levelTrimDb;
        std::printf("%-15s %8.2f   %+5.1f  (%+5.1f, %+5.1f)\n", m->id, level, first - level, m->levelTrimDb,
                    level + m->levelTrimDb - first);
        std::fflush(stdout);
    }
    return 0;
}

int render(const char* in, const char* out, const std::string& source, const std::string& knobs, double volts,
           int factor) {
    std::vector<double> x;
    double fs = 0;
    if (!wav::read(in, x, fs)) { std::fprintf(stderr, "cannot read %s (PCM or float WAV)\n", in); return 1; }
    factor = std::max(1, factor);
    Comp c;
    c.setPositions(positionsFor(*gModel, parseKnobs(knobs)));
    c.prepare(*gModel, fs * factor, {.source = args::source(source)});
    const std::vector<double> result = wav::oversampled(x, factor, volts, [&c](double v) { return c.process(v); });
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
    gModel = args::model(argc, argv, models::all(), "comptool", modelGiven);
    if (argc < 2) { std::fprintf(stderr, "usage: see the top of tools/comptool.cpp\n"); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "models") {
        for (const CompModel* m : models::all()) {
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
        const double amp = std::atof(argv[6]);
        const bool step = argc >= 11;
        return tran(argv[2], std::atof(argv[3]), argv[4], std::atof(argv[5]), amp, std::atof(argv[7]), argv[8],
                    step ? std::atof(argv[9]) : amp, step ? std::atof(argv[10]) : 1e9, !nocomp);
    }
    if (cmd == "curve") return curve(argc >= 3 ? argv[2] : nullptr);
    if (cmd == "times") return times(argc >= 3 ? argv[2] : nullptr);
    if (cmd == "render" && argc >= 6)
        return render(argv[2], argv[3], argv[4], argv[5], argc >= 7 ? std::atof(argv[6]) : 1.0,
                      argc >= 8 ? std::atoi(argv[7]) : 4);
    if (cmd == "bench") return benchmark(argc >= 3 ? std::atoi(argv[2]) : 5, !modelGiven);
    if (cmd == "op") return op();
    if (cmd == "loudness") return loudness(argc >= 3 ? std::atof(argv[2]) : 0.25);
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
