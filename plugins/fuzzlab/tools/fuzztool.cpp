// Offline checks of the fuzz DSP against the SPICE reference, and renders to listen to.
//
//   fuzztool [--model <id>] <command> ...      (default model: the first in fuzztool models)
//
//   models
//       Lists the model ids and their knobs.
//   op
//       DC operating point (line source, knobs at their starting rotations).
//   tran <line|single|humbucker> <fs> <pots> <freq> <amp> <seconds> <out.csv> [nocomp]
//       Sine input from the DC operating point; writes time, vin, vout. <pots>: the pots'
//       positions t, comma-separated, in the model's knob order and then the guitar's
//       volume (ignored for line), e.g. 0.5,1,1 (see fuzz::Positions).
//   render <in.wav> <out.wav> <line|single|humbucker> <knobs> <guitar volume> [volts] [oversampling]
//       A DI recording through the model. <knobs>: rotations 0..1, comma-separated, in the
//       model's knob order; <guitar volume>: 0..1. [volts]: input volts at digital full scale
//       (default 1, a hot single coil). [oversampling]: factor (default 4). Writes 32-bit
//       float, the circuit's volts as samples (full scale = 1 V).
//   loudness [peak volts]
//       For every model at its starting knobs: loudness of a plucked-guitar riff (single coil,
//       DI-compensated, 0.25 V peak by default, the guitar at full volume), K-weighted
//       (ITU-R BS.1770), against the dry signal. The riff is a 48 kHz recording, run as the
//       plugin runs it at High quality: oversampled 4x, the circuit at 192 kHz. Then the trim
//       that would match the model to the first, its levelTrimDb and the difference left with
//       it.
//   bench [runs]
//       CPU cost and Newton iterations of every model (or --model's) at both Quality rates,
//       the knobs sweeping (core/tools/Bench.h; tools/bench.py runs it).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Args.h"
#include "Bench.h"
#include "Fuzz.h"
#include "Loudness.h"
#include "Transient.h"
#include "Wav.h"
#include "models/Models.h"

using namespace fuzz;

namespace {
const FuzzModel* gModel = nullptr;

// <pots>: the knobs' positions, then the guitar volume's.
Positions parsePositions(const std::string& s) {
    const std::vector<double> v = args::list(s);
    const int n = gModel->numKnobs();
    if ((int)v.size() != n + 1) {
        std::fprintf(stderr, "%s has %d knobs: give %d positions (the knobs, then the guitar volume)\n", gModel->id, n,
                     n + 1);
        std::exit(2);
    }
    Positions t{};
    for (int k = 0; k < n; ++k) t[(size_t)k] = v[(size_t)k];
    t[kGuitarVolume] = v.back();
    return t;
}

int tran(const std::string& source, double fs, const std::string& pots, double freq, double amp, double secs,
         const char* path, bool comp) {
    Fuzz f;
    f.setPositions(parsePositions(pots));
    f.prepare(*gModel, fs, {.source = args::source(source), .diCompensation = comp});
    return tools::sineTransient([&f](double v) { return f.process(v); }, [&f] { return f.circuit().lastIterations(); },
                                fs, freq, amp, secs, path);
}

int op() {
    Fuzz f;
    f.prepare(*gModel, 96000, {.source = Source::Line});
    const auto& v = f.circuit().dcNodeVoltages();
    for (size_t k = 1; k < v.size(); ++k) std::printf("node %zu: %.4f V\n", k, v[k]);
    return 0;
}

// The fuzz for core/tools/Bench.h, the guitar's volume full up.
struct BenchFuzz {
    Fuzz f;
    double process(double vin) { return f.process(vin); }
    void move(double t) {
        std::array<double, kMaxKnobs> r{};
        for (int k = 0; k < kMaxKnobs; ++k) r[(size_t)k] = bench::sweep(t, k);
        f.setControls(r, 1.0);
    }
    int iterations() const { return f.circuit().lastIterations(); }
    int factorizations() const { return f.circuit().lastFactorizations(); }
    bool fellBack() const { return f.circuit().lastFellBack(); }
};

int benchmark(int runs, bool every) {
    const auto make = [](const FuzzModel& m, double fs) {
        BenchFuzz b;
        b.f.prepare(m, fs, {.source = Source::SingleCoil});
        return b;
    };
    return bench::runModels("fuzzlab", models::all(), every ? nullptr : gModel, make, runs);
}

int loudness(double peakVolts) {
    const int factor = 4;
    const lufs::Reference ref(48000, peakVolts);
    std::printf("plucked riff, single coil (DI-compensated), %.2f V peak, knobs at their start, K-weighted, dB "
                "relative to the dry signal\n", peakVolts);
    std::printf("%-15s %8s   %s\n", "model", "dB", "trim to the first  (now, after now)");
    double first = 0.0;
    for (const FuzzModel* m : models::all()) {
        Fuzz f;
        f.prepare(*m, ref.fs * factor, {.source = Source::SingleCoil});
        for (int n = 0; n < (int)(0.2 * ref.fs * factor); ++n) f.process(0.0);
        const double db = ref.levelDb(wav::oversampled(ref.riff, factor, 1.0, [&f](double v) { return f.process(v); }));
        if (m == models::all()[0]) first = db + m->levelTrimDb;
        std::printf("%-15s %8.2f   %+5.1f  (%+5.1f, %+5.1f)\n", m->id, db, first - db, m->levelTrimDb,
                    db + m->levelTrimDb - first);
        std::fflush(stdout);
    }
    return 0;
}

int render(const char* in, const char* out, const std::string& source, const std::string& knobs, double guitarVolume,
           double volts, int factor) {
    std::vector<double> x;
    double fs = 0;
    if (!wav::read(in, x, fs)) { std::fprintf(stderr, "cannot read %s (PCM or float WAV)\n", in); return 1; }
    const std::vector<double> k = args::list(knobs);
    if ((int)k.size() != gModel->numKnobs()) {
        std::fprintf(stderr, "%s has %d knobs:", gModel->id, gModel->numKnobs());
        for (int i = 0; i < gModel->numKnobs(); ++i) std::fprintf(stderr, " %s", gModel->knobs[(size_t)i].name);
        std::fprintf(stderr, "\n");
        return 2;
    }
    factor = std::max(1, factor);
    std::array<double, kMaxKnobs> rot{};
    for (size_t i = 0; i < k.size(); ++i) rot[i] = k[i];
    Fuzz f;
    f.prepare(*gModel, fs * factor, {.source = args::source(source)});
    f.setControls(rot, guitarVolume);
    // the knobs moved after the DC operating point was found: let the circuit settle
    for (int n = 0; n < (int)(0.5 * fs * factor); ++n) f.process(0.0);
    const std::vector<double> result = wav::oversampled(x, factor, volts, [&f](double v) { return f.process(v); });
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
    gModel = args::model(argc, argv, models::all(), "fuzztool", modelGiven);
    if (argc < 2) { std::fprintf(stderr, "usage: see the top of tools/fuzztool.cpp\n"); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "models") {
        for (const FuzzModel* m : models::all()) {
            std::printf("%s\t%s\t", m->id, m->name);
            for (int k = 0; k < m->numKnobs(); ++k) std::printf("%s%s", k ? "," : "", m->knobs[(size_t)k].name);
            std::printf("\n");
        }
        return 0;
    }
    const bool nocomp = args::takeLast(argc, argv, "nocomp");
    if (cmd == "tran" && argc >= 9)
        return tran(argv[2], std::atof(argv[3]), argv[4], std::atof(argv[5]), std::atof(argv[6]), std::atof(argv[7]),
                    argv[8], !nocomp);
    if (cmd == "render" && argc >= 7)
        return render(argv[2], argv[3], argv[4], argv[5], std::atof(argv[6]), argc >= 8 ? std::atof(argv[7]) : 1.0,
                      argc >= 9 ? std::atoi(argv[8]) : 4);
    if (cmd == "bench") return benchmark(argc >= 3 ? std::atoi(argv[2]) : 5, !modelGiven);
    if (cmd == "op") return op();
    if (cmd == "loudness") return loudness(argc >= 3 ? std::atof(argv[2]) : 0.25);
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
