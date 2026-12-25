// Offline checks of the spring reverb DSP against the SPICE reference, and renders to listen to.
//
//   springtool [--model <id>] <command> ...      (default model: the first in springtool models)
//
//   models
//       Lists the model ids and their knobs.
//   pans
//       Lists the pans: their springs and how many modes each takes.
//   op
//       DC operating point (line source, knobs at their starting rotations): the bias probes,
//       then every node.
//   tran <line|single|humbucker> <fs> <pots> <freq> <amp> <seconds> <out.csv> [emf volts hz] [nocomp]
//       The circuit alone, as SPICE has it (the pan's coils in it, its springs still): a sine
//       input from the DC operating point; writes time, vin, vout and the current into the pan's
//       input coil. <pots>: the pots' positions t, comma-separated, dwell, mix, tone (as many as
//       the model has knobs). [emf volts hz]: a sine induced in the pan's output coil, for the way
//       back from the springs.
//   levels [volts] [knobs] [pan]
//       What a 1 kHz tone of [volts] RMS (0.05 by default, line source) sends into the pan and
//       gets back, at these rotations (the model's start by default): averaged over tones around
//       1 kHz, since a pan answers every frequency differently.
//   ir <out.wav> [pan] [seconds]
//       The pan alone: its answer to a pulse of current, at 96 kHz.
//   render <in.wav> <out.wav> <line|single|humbucker> <knobs> [pan] [volts] [oversampling]
//       A DI recording through the model. <knobs>: rotations 0..1, comma-separated. [pan]: its
//       number (0 by default). [volts]: input volts at digital full scale (default 1, a hot
//       single coil). [oversampling]: factor (default 2). Writes 32-bit float, the circuit's
//       volts as samples (full scale = 1 V).
//   loudness [peak volts]
//       For every model at its starting knobs: loudness of a plucked-guitar riff (single coil,
//       DI-compensated, 0.25 V peak by default), K-weighted (ITU-R BS.1770), against the dry
//       signal, run as the plugin runs it at High quality; the trim that would match the model to
//       the first, its levelTrimDb and the difference left with it.
//   bench [runs]
//       CPU cost and Newton iterations of every model (or --model's) at both Quality rates,
//       the knobs sweeping, on the pan TANK starts on (core/tools/Bench.h; tools/bench.py runs it).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Args.h"
#include "Bench.h"
#include "Loudness.h"
#include "Reverb.h"
#include "Wav.h"
#include "models/Models.h"

using namespace reverb;

namespace {
const ReverbModel* gModel = nullptr;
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
         const char* path, double emf, double emfHz, bool comp) {
    Reverb r;
    r.setPositions(parseKnobs(pots));
    r.prepare(*gModel, fs, {.source = args::source(source), .diCompensation = comp});
    FILE* fh = args::output(path);
    std::fprintf(fh, "t,vin,vout,send\n");
    const int n = (int)(secs * fs);
    int maxIt = 0;
    long sumIt = 0;
    for (int k = 0; k < n; ++k) {
        const double t = k / fs, w = 2.0 * std::numbers::pi * t;
        const double vin = amp * std::sin(w * freq);
        const double out = r.processCircuit(vin, emf * std::sin(w * emfHz));
        std::fprintf(fh, "%.9f,%.9f,%.9f,%.12f\n", t, vin, out, r.sendAmps());
        maxIt = std::max(maxIt, r.circuit().lastIterations());
        sumIt += r.circuit().lastIterations();
    }
    args::close(fh, path);
    std::printf("Newton iterations per sample: mean %.2f, max %d\n", (double)sumIt / n, maxIt);
    return 0;
}

int op() {
    Reverb r;
    r.prepare(*gModel, 96000, {.source = Source::Line});
    for (const BiasPoint& b : r.bias())
        if (b.name != nullptr) std::printf("%-12s %.3f V\n", b.name, b.volts);
    const auto& v = r.circuit().dcNodeVoltages();
    for (size_t k = 1; k < v.size(); ++k) std::printf("node %zu: %.4f V\n", k, v[k]);
    return 0;
}

int listPans() {
    Reverb r;
    for (const Pan& p : pans()) {
        std::printf("%s\t%s\t%.1f s\t", p.id, p.name, p.decay);
        for (int s = 0; s < p.count; ++s)
            std::printf("%s%.1f ms to %.0f Hz", s == 0 ? "" : ", ", 1e3 * p.springs[(size_t)s].delay,
                        p.springs[(size_t)s].transition);
        std::printf("\n");
    }
    return 0;
}

int levels(double volts, const char* knobs, int pan) {
    const double fs = 96000.0;
    std::printf("%s, pan %s, %.0f mV RMS in, tones around 1 kHz\n", gModel->name, pans()[(size_t)pan].name, 1e3 * volts);
    std::printf("%8s %10s %12s %10s %10s\n", "Hz", "send mA", "ampere-turns", "return mV", "out mV");
    double sums[4] = {};
    const int tones = 9;
    for (int k = 0; k < tones; ++k) {
        const double hz = 1000.0 * std::pow(2.0, (k - tones / 2) / 24.0) * 1.0037;
        Reverb r;
        r.setPan(pan);
        if (knobs != nullptr) r.setPositions(positionsFor(*gModel, parseKnobs(knobs)));
        r.prepare(*gModel, fs, {.source = Source::Line});
        const int settle = (int)(4.0 * fs), n = (int)(1.0 * fs);
        double send = 0.0, ret = 0.0, out = 0.0;
        for (int i = 0; i < settle + n; ++i) {
            const double y = r.process(volts * std::numbers::sqrt2 * std::sin(2.0 * std::numbers::pi * hz * i / fs));
            if (i < settle) continue;
            send += r.sendAmps() * r.sendAmps();
            ret += r.returnVolts() * r.returnVolts();
            out += y * y;
        }
        const double v[4] = {1e3 * std::sqrt(send / n), gModel->input.turns * std::sqrt(send / n), 1e3 * std::sqrt(ret / n),
                             1e3 * std::sqrt(out / n)};
        std::printf("%8.1f %10.2f %12.2f %10.3f %10.2f\n", hz, v[0], v[1], v[2], v[3]);
        for (int j = 0; j < 4; ++j) sums[j] += v[j] * v[j];
    }
    std::printf("%8s %10.2f %12.2f %10.3f %10.2f\n", "RMS", std::sqrt(sums[0] / tones), std::sqrt(sums[1] / tones),
                std::sqrt(sums[2] / tones), std::sqrt(sums[3] / tones));
    return 0;
}

int impulse(const char* path, int pan, double secs) {
    const double fs = 96000.0;
    Tank tank;
    tank.prepare(fs, pan, gModel->input, gModel->output);
    std::vector<double> y((size_t)(secs * fs));
    // one ampere-turn for a tank sample: well under the core's saturation
    for (size_t k = 0; k < y.size(); ++k) y[k] = tank.process(k < 2 ? 1.0 / gModel->input.turns : 0.0);
    double peak = 0.0;
    for (const double v : y) peak = std::max(peak, std::abs(v));
    for (double& v : y) v *= 0.9 / peak;
    std::printf("pan %s: peak %.3g V per ampere-turn, written at 0.9\n", pans()[(size_t)pan].name, peak);
    if (wav::write(path, y, fs)) return 0;
    std::fprintf(stderr, "cannot write %s\n", path);
    return 1;
}

// The reverb for core/tools/Bench.h.
struct BenchReverb {
    Reverb r;
    double process(double vin) { return r.process(vin); }
    void move(double t) {
        Knobs k{};
        for (int i = 0; i < kMaxKnobs; ++i) k[(size_t)i] = bench::sweep(t, i);
        r.setControls(k);
    }
    int iterations() const { return r.circuit().lastIterations(); }
    int factorizations() const { return r.circuit().lastFactorizations(); }
    bool fellBack() const { return r.circuit().lastFellBack(); }
};

int benchmark(int runs, bool every) {
    const auto make = [](const ReverbModel& m, double fs) {
        BenchReverb b;
        b.r.setPan(kDefaultPan);
        b.r.prepare(m, fs, {.source = Source::SingleCoil});
        return b;
    };
    return bench::runModels("springlab", models::all(), every ? nullptr : gModel, make, runs);
}

int loudness(double peakVolts) {
    const int factor = 2;
    const lufs::Reference ref(48000, peakVolts);
    std::printf("plucked riff, single coil (DI-compensated), %.2f V peak, knobs at their start, K-weighted, dB "
                "relative to the dry signal\n", peakVolts);
    std::printf("%-15s %8s   %s\n", "model", "dB", "trim to the first  (now, after now)");
    double first = 0.0;
    for (const ReverbModel* m : models::all()) {
        Reverb r;
        r.prepare(*m, ref.fs * factor, {.source = Source::SingleCoil});
        for (int n = 0; n < (int)(0.2 * ref.fs * factor); ++n) r.process(0.0);
        const double level = ref.levelDb(wav::oversampled(ref.riff, factor, 1.0, [&r](double v) { return r.process(v); }));
        if (m == models::all()[0]) first = level + m->levelTrimDb;
        std::printf("%-15s %8.2f   %+5.1f  (%+5.1f, %+5.1f)\n", m->id, level, first - level, m->levelTrimDb,
                    level + m->levelTrimDb - first);
        std::fflush(stdout);
    }
    return 0;
}

int render(const char* in, const char* out, const std::string& source, const std::string& knobs, int pan, double volts,
           int factor) {
    std::vector<double> x;
    double fs = 0;
    if (!wav::read(in, x, fs)) { std::fprintf(stderr, "cannot read %s (PCM or float WAV)\n", in); return 1; }
    factor = std::max(1, factor);
    Reverb r;
    r.setPan(pan);
    r.setPositions(positionsFor(*gModel, parseKnobs(knobs)));
    r.prepare(*gModel, fs * factor, {.source = args::source(source)});
    const std::vector<double> result = wav::oversampled(x, factor, volts, [&r](double v) { return r.process(v); });
    double peak = 0;
    for (const double v : result) peak = std::max(peak, std::abs(v));
    std::printf("%zu samples at %.0f Hz (circuit at %.0f Hz), output peak %.3f V\n", x.size(), fs, fs * factor, peak);
    if (wav::write(out, result, fs)) return 0;
    std::fprintf(stderr, "cannot write %s\n", out);
    return 1;
}

int panArg(const char* s) {
    const int pan = std::atoi(s);
    if (pan >= 0 && pan < (int)pans().size()) return pan;
    std::fprintf(stderr, "no pan %s (see: springtool pans)\n", s);
    std::exit(2);
}
}  // namespace

int main(int argc, char** argv) {
    bool modelGiven = false;
    gModel = args::model(argc, argv, models::all(), "springtool", modelGiven);
    if (argc < 2) { std::fprintf(stderr, "usage: see the top of tools/springtool.cpp\n"); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "models") {
        for (const ReverbModel* m : models::all()) {
            std::printf("%s\t%s\t", m->id, m->name);
            const char* sep = "";
            for (const KnobSpec& k : m->knobs)
                if (k.name != nullptr) { std::printf("%s%s", sep, k.name); sep = ","; }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "pans") return listPans();
    const bool nocomp = args::takeLast(argc, argv, "nocomp");
    if (cmd == "tran" && argc >= 9) {
        const bool emf = argc >= 12 && std::string(argv[9]) == "emf";
        return tran(argv[2], std::atof(argv[3]), argv[4], std::atof(argv[5]), std::atof(argv[6]), std::atof(argv[7]),
                    argv[8], emf ? std::atof(argv[10]) : 0.0, emf ? std::atof(argv[11]) : 0.0, !nocomp);
    }
    if (cmd == "levels")
        return levels(argc >= 3 ? std::atof(argv[2]) : 0.05, argc >= 4 ? argv[3] : nullptr, argc >= 5 ? panArg(argv[4]) : 1);
    if (cmd == "ir" && argc >= 3)
        return impulse(argv[2], argc >= 4 ? panArg(argv[3]) : 0, argc >= 5 ? std::atof(argv[4]) : 4.0);
    if (cmd == "render" && argc >= 6)
        return render(argv[2], argv[3], argv[4], argv[5], argc >= 7 ? panArg(argv[6]) : 0,
                      argc >= 8 ? std::atof(argv[7]) : 1.0, argc >= 9 ? std::atoi(argv[8]) : 2);
    if (cmd == "bench") return benchmark(argc >= 3 ? std::atoi(argv[2]) : 5, !modelGiven);
    if (cmd == "op") return op();
    if (cmd == "loudness") return loudness(argc >= 3 ? std::atof(argv[2]) : 0.25);
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
