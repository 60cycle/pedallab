// Offline checks of the phaser DSP against the SPICE reference, and renders to listen to.
//
//   phasetool [--model <id>] [--part <i>=<value> ...] [--knobs <speed,depth>] <command> ...
//
// --model: default the first in phasetool models. --part: part value i (PhaseModel::parts, the
// Guts panel's rows in order) instead of the model's, for every command. --knobs: the knobs'
// rotations 0..1 for op, tran and response (default: the model's starting rotations), which
// matters where a knob is in the audio path (the Tremulator's DEPTH).
//
//   models
//       Lists the model ids, their knobs and their Mode switch's positions.
//   op
//       DC operating points of both circuits (line source, knobs at their starting rotations).
//   lfo <fs> <speed[,depth]> <seconds> <out.csv> [mode]
//       The LFO alone from its start, knobs as rotations 0..1 (depth default 0.5), the Mode
//       switch at [mode] (default 0, up): writes time and what the display follows
//       (Phaser::sweepSignal), the lamp's or LED's current (mA) and the filament's temperature
//       (K; 0 for an LED), the photocells' resistances; prints the rate and the ranges over the
//       last full cycles.
//   tran <line|single|humbucker> <fs> <mode> <held> <freq> <amp> <seconds> <out.csv> [nocomp]
//       Sine input from the DC operating point, the LFO's work held (<held>, below), <mode> 0
//       or 1 (the switch up or down); writes time, vin, vout.
//   response <fs> <mode> <held> <out.csv>
//       Small-signal frequency response (line source) with the LFO's work held: an impulse of
//       1 mV for one sample after 0.5 s, less the same run without it, its spectrum over 1 s;
//       writes frequency (Hz), gain (dB) and phase (degrees); prints the notches.
//
// <held>: the control voltages (the JFET gates), the photocells' resistances (ohms) or the OTAs'
// bias current (amps, all of them), comma-separated; one value for all.
//   render <in.wav> <out.wav> <line|single|humbucker> <speed,depth> <mode> [volts] [oversampling]
//       A DI recording through the model. Knobs as rotations 0..1 (a model's missing knob is
//       ignored). [volts]: input volts at digital full scale (default 1, a hot single coil).
//       [oversampling]: factor (default 2). Writes 32-bit float, the circuit's volts as samples.
//   loudness [peak volts]
//       For every model and Mode position: loudness of a plucked-guitar riff (single coil,
//       DI-compensated, 0.25 V peak by default) with SPEED at its starting rotation, K-weighted
//       (ITU-R BS.1770), against the dry signal; then the trim that would match the model to
//       the first, its levelTrimDb and the difference left with it.
//   bench [runs]
//       CPU cost and Newton iterations of every model (or --model's) at both Quality rates,
//       the knobs sweeping, the LFO running, the Mode switch up, --part's values in --model
//       (core/tools/Bench.h; tools/bench.py runs it). The iterations count the LFO's circuit too.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "Args.h"
#include "Bench.h"
#include "Loudness.h"
#include "Phaser.h"
#include "Wav.h"
#include "models/Models.h"

using namespace phase;

namespace {
constexpr double kPi = std::numbers::pi;

const PhaseModel* gModel = nullptr;
std::vector<std::pair<int, double>> gParts;  // --part
std::optional<std::array<double, kMaxKnobs>> gKnobs;  // --knobs

// The knobs at --knobs' rotations, before prepare (else the model's starting ones).
void setKnobs(Phaser& p) {
    if (gKnobs) p.setPositions(positionsFor(*gModel, *gKnobs));
}

// The model's part values with --part's changes, or the model's own.
std::optional<PartValues> parts() {
    if (gParts.empty()) return std::nullopt;
    PartValues v = gModel->defaultParts();
    for (const auto& [i, value] : gParts) v[(size_t)i] = value;
    return v;
}

int listModels() {
    for (const PhaseModel* m : models::all()) {
        std::printf("%s\t%s\t", m->id, m->name);
        for (int k = 0; k < kMaxKnobs; ++k) std::printf("%s%s", k ? "," : "", m->hasKnob(k) ? m->knobs[(size_t)k].name : "-");
        if (m->hasModes()) std::printf("\t%s/%s", m->modes[0], m->modes[1]);
        std::printf("\n");
    }
    return 0;
}

// <held> as Phaser::hold takes it: every control and every photocell from the list.
Held parseHeld(const std::string& s) {
    const std::vector<double> v = args::list(s);
    Held h;
    for (size_t k = 0; k < h.volts.size(); ++k) h.volts[k] = v[std::min(k, v.size() - 1)];
    for (size_t k = 0; k < h.cellOhms.size(); ++k) h.cellOhms[k] = v[std::min(k, v.size() - 1)];
    h.biasAmps = v[0];
    return h;
}

int op() {
    Phaser p;
    setKnobs(p);
    p.prepare(*gModel, 96000, {.source = Source::Line, .parts = parts()});
    for (int s = 0; s < p.numStages(); ++s) {
        const auto& v = p.stage(s).dcNodeVoltages();
        for (size_t k = 1; k < v.size(); ++k) std::printf("audio %d node %zu: %.4f V\n", s, k, v[k]);
    }
    const auto& l = p.lfoCircuit().dcNodeVoltages();
    for (size_t k = 1; k < l.size(); ++k) std::printf("lfo node %zu: %.4f V\n", k, l[k]);
    if (p.hasLamp()) std::printf("lamp: %.3f mA, %.0f K\n", 1e3 * p.lampAmps(), p.lampKelvin());
    if (p.hasLed()) std::printf("LED: %.3f mA\n", 1e3 * p.ledAmps());
    if (p.numOtas() > 0) std::printf("OTA bias: %.3f uA in all\n", 1e6 * p.biasAmps());
    for (int k = 0; k < p.numCells(); ++k) std::printf("photocell %d: %.4g ohm\n", k + 1, p.cellOhms(k));
    for (const auto& b : p.bias())
        if (b.name != nullptr) std::printf("%s: %.4f V\n", b.name, b.volts);
    return 0;
}

// The rate from the control's upward crossings of the middle of its range, after the first
// two (the start), and the range over the same cycles.
int lfo(double fs, const std::string& knobs, double secs, const char* path, int mode) {
    const std::vector<double> rot = args::list(knobs);
    Phaser p;
    p.setMode(mode);
    p.prepare(*gModel, fs, {.source = Source::Line, .parts = parts()});
    p.setControls({rot[0], rot.size() > 1 ? rot[1] : 0.5});
    const int n = (int)(secs * fs), cells = p.numCells();
    std::vector<double> c((size_t)n), amps((size_t)n);
    std::vector<std::vector<double>> ohms((size_t)cells, std::vector<double>((size_t)n));
    FILE* fh = args::output(path);
    std::fprintf(fh, "t,control,lamp_mA,lamp_K");
    for (int j = 0; j < cells; ++j) std::fprintf(fh, ",ldr%d", j + 1);
    std::fprintf(fh, "\n");
    for (int k = 0; k < n; ++k) {
        p.process(0.0);
        c[(size_t)k] = p.sweepSignal();
        amps[(size_t)k] = p.hasLed() ? p.ledAmps() : p.lampAmps();
        for (int j = 0; j < cells; ++j) ohms[(size_t)j][(size_t)k] = p.cellOhms(j);
        if (k % 16 == 0) {
            std::fprintf(fh, "%.6f,%.6f,%.6f,%.3f", k / fs, c[(size_t)k], 1e3 * amps[(size_t)k], p.hasLamp() ? p.lampKelvin() : 0.0);
            for (int j = 0; j < cells; ++j) std::fprintf(fh, ",%.6g", ohms[(size_t)j][(size_t)k]);
            std::fprintf(fh, "\n");
        }
    }
    args::close(fh, path);
    if (p.hasLamp() || p.hasLed()) {
        const auto [a, b] = std::minmax_element(amps.begin() + n / 2, amps.end());
        std::printf("%s %.2f .. %.2f mA;", p.hasLed() ? "LED" : "lamp", 1e3 * *a, 1e3 * *b);
        for (int j = 0; j < cells; ++j) {
            const auto [r0, r1] = std::minmax_element(ohms[(size_t)j].begin() + n / 2, ohms[(size_t)j].end());
            std::printf(" LDR%d %.3g .. %.3g;", j + 1, *r0, *r1);
        }
        std::printf("\n");
    }
    const auto [lo, hi] = std::minmax_element(c.begin() + n / 2, c.end());
    const double mid = 0.5 * (*lo + *hi);
    std::vector<double> ups;
    for (int k = 1; k < n; ++k)
        if (c[(size_t)k - 1] < mid && c[(size_t)k] >= mid) ups.push_back(k / fs);
    char range[64] = "";  // the control's, in volts, or the OTAs' bias; photocells' are above
    if (p.numOtas() > 0) std::snprintf(range, sizeof range, ", bias %.2f .. %.2f uA", 1e6 * std::exp(*lo), 1e6 * std::exp(*hi));
    else if (!cells) std::snprintf(range, sizeof range, ", control %.4f .. %.4f V", *lo, *hi);
    if (ups.size() < 4) {
        std::printf("fewer than 4 cycles in %.1f s%s\n", secs, range);
        return 0;
    }
    const double period = (ups.back() - ups[2]) / (double)(ups.size() - 3);
    double rise = 0.0;  // the time the control (or LDR1's conductance) spends rising, over the last cycle
    for (int k = (int)(ups[ups.size() - 2] * fs); k < (int)(ups.back() * fs); ++k) rise += c[(size_t)k] > c[(size_t)k - 1];
    std::printf("rate %.3f Hz (period %.3f s)%s, rising %.0f%% of the cycle\n", 1.0 / period, period, range,
                100.0 * rise / fs / period);
    return 0;
}

int tran(const std::string& source, double fs, int mode, const std::string& held, double freq, double amp,
         double secs, const char* path, bool comp) {
    Phaser p;
    setKnobs(p);
    p.setMode(mode);
    p.hold(parseHeld(held));
    p.prepare(*gModel, fs, {.source = args::source(source), .diCompensation = comp, .parts = parts()});
    FILE* fh = args::output(path);
    std::fprintf(fh, "t,vin,vout\n");
    const int n = (int)(secs * fs);
    int maxIt = 0;
    long sumIt = 0;
    for (int k = 0; k < n; ++k) {
        const double t = k / fs;
        const double vin = amp * std::sin(2.0 * kPi * freq * t);
        std::fprintf(fh, "%.9f,%.9f,%.9f\n", t, vin, p.process(vin));
        maxIt = std::max(maxIt, p.lastIterations());
        sumIt += p.lastIterations();
    }
    args::close(fh, path);
    std::printf("Newton iterations per sample: mean %.2f, max %d\n", (double)sumIt / n, maxIt);
    return 0;
}

int response(double fs, int mode, const std::string& held, const char* path) {
    // the impulse's run less the same run without it: what the circuit still settles from its
    // operating point (microvolts, for seconds) is not in the response
    Phaser p, rest;
    for (Phaser* q : {&p, &rest}) {
        setKnobs(*q);
        q->setMode(mode);
        q->hold(parseHeld(held));
        q->prepare(*gModel, fs, {.source = Source::Line, .parts = parts()});
        for (int k = 0; k < (int)(0.5 * fs); ++k) q->process(0.0);
    }
    const double amp = 1e-3;
    const int n = (int)fs;
    std::vector<double> h((size_t)n);
    for (int k = 0; k < n; ++k) h[(size_t)k] = (p.process(k == 0 ? amp : 0.0) - rest.process(0.0)) / amp;
    FILE* fh = args::output(path);
    std::fprintf(fh, "f,db,deg\n");
    std::vector<double> f, db;
    for (double hz = 20.0; hz <= 20000.0; hz *= std::pow(2.0, 1.0 / 48.0)) {
        double re = 0.0, im = 0.0;
        for (int k = 0; k < n; ++k) {
            re += h[(size_t)k] * std::cos(2.0 * kPi * hz * k / fs);
            im -= h[(size_t)k] * std::sin(2.0 * kPi * hz * k / fs);
        }
        f.push_back(hz);
        db.push_back(10.0 * std::log10(re * re + im * im + 1e-30));
        std::fprintf(fh, "%.3f,%.4f,%.3f\n", hz, db.back(), std::atan2(im, re) * 180.0 / kPi);
    }
    args::close(fh, path);
    std::printf("notches:");
    for (size_t k = 1; k + 1 < db.size(); ++k)
        if (db[k] < db[k - 1] && db[k] < db[k + 1] && db[k] < -6.0) std::printf("  %.0f Hz (%.1f dB)", f[k], db[k]);
    std::printf("\n");
    return 0;
}

int render(const char* in, const char* out, const std::string& source, const std::string& knobs, int mode,
           double volts, int factor) {
    std::vector<double> x;
    double fs = 0;
    if (!wav::read(in, x, fs)) { std::fprintf(stderr, "cannot read %s (PCM or float WAV)\n", in); return 1; }
    const std::vector<double> k = args::list(knobs);
    std::array<double, kMaxKnobs> rot{0.5, 0.5};
    for (size_t i = 0; i < k.size() && i < rot.size(); ++i) rot[i] = k[i];
    factor = std::max(1, factor);
    Phaser p;
    p.setMode(mode);
    p.prepare(*gModel, fs * factor, {.source = args::source(source), .parts = parts()});
    p.setControls(rot);
    const std::vector<double> result = wav::oversampled(x, factor, volts, [&p](double v) { return p.process(v); });
    double peak = 0;
    for (const double v : result) peak = std::max(peak, std::abs(v));
    std::printf("%zu samples at %.0f Hz (circuit at %.0f Hz), output peak %.3f V\n", x.size(), fs, fs * factor, peak);
    if (wav::write(out, result, fs)) return 0;
    std::fprintf(stderr, "cannot write %s\n", out);
    return 1;
}

// The phaser for core/tools/Bench.h: the audio path and the LFO.
struct BenchPhaser {
    Phaser p;
    double process(double vin) { return p.process(vin); }
    void move(double t) {
        std::array<double, kMaxKnobs> r{};
        for (int k = 0; k < kMaxKnobs; ++k) r[(size_t)k] = bench::sweep(t, k);
        p.setControls(r);
    }
    int iterations() const { return p.lastIterations() + p.lfoCircuit().lastIterations(); }
    bool fellBack() const {
        bool any = p.lfoCircuit().lastFellBack();
        for (int s = 0; s < p.numStages(); ++s) any |= p.stage(s).lastFellBack();
        return any;
    }
};

int benchmark(int runs, bool every) {
    bench::header();
    for (const PhaseModel* m : models::all()) {
        if (!every && m != gModel) continue;
        for (const double fs : bench::kRates) {
            const auto make = [&] {
                BenchPhaser b;
                b.p.prepare(*m, fs, {.source = Source::SingleCoil, .parts = m == gModel ? parts() : std::nullopt});
                return b;
            };
            bench::print("phaselab", m->id, fs, bench::run(make, fs, runs));
        }
    }
    return 0;
}

int loudness(double peakVolts) {
    const double fs = 96000;
    std::vector<double> riff = lufs::guitarRiff(fs);
    for (double& v : riff) v *= peakVolts;
    const double dryDb = lufs::kLoudnessDb(riff, fs);
    std::printf("plucked riff, single coil (DI-compensated), %.2f V peak, SPEED at its start, K-weighted, dB "
                "relative to the dry signal\n", peakVolts);
    std::printf("%-12s %8s %8s   %s\n", "model", "mode", "dB", "trim to the first  (now, after now)");
    double first = 0.0;
    for (const PhaseModel* m : models::all()) {
        double mean = 0.0;
        const int modes = m->hasModes() ? 2 : 1;
        for (int mode = 0; mode < modes; ++mode) {
            Phaser p;
            p.setMode(mode);
            p.prepare(*m, fs, {.source = Source::SingleCoil});
            for (int n = 0; n < (int)(0.2 * fs); ++n) p.process(0.0);
            std::vector<double> y(riff.size());
            for (size_t n = 0; n < riff.size(); ++n) y[n] = p.process(riff[n]);
            const double db = lufs::kLoudnessDb(y, fs) - dryDb;
            mean += db / modes;
            std::printf("%-12s %8s %8.2f\n", m->id, m->hasModes() ? m->modes[(size_t)mode] : "-", db);
        }
        if (m == models::all()[0]) first = mean + m->levelTrimDb;
        std::printf("%-12s %8s %8.2f   %+5.1f  (%+5.1f, %+5.1f)\n", m->id, "mean", mean, first - mean, m->levelTrimDb,
                    mean + m->levelTrimDb - first);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    gModel = models::all()[0];
    bool modelGiven = false;
    if (argc >= 3 && std::strcmp(argv[1], "--model") == 0) {
        modelGiven = true;
        gModel = models::find(argv[2]);
        if (gModel == nullptr) { std::fprintf(stderr, "unknown model %s (see: phasetool models)\n", argv[2]); return 2; }
        argc -= 2;
        argv += 2;
    }
    while (argc >= 3 && (std::strcmp(argv[1], "--part") == 0 || std::strcmp(argv[1], "--knobs") == 0)) {
        if (std::strcmp(argv[1], "--knobs") == 0) {
            const std::vector<double> r = args::list(argv[2]);
            gKnobs = std::array<double, kMaxKnobs>{r.empty() ? 0.5 : r[0], r.size() > 1 ? r[1] : 0.5};
            argc -= 2;
            argv += 2;
            continue;
        }
        const char* eq = std::strchr(argv[2], '=');
        const int i = std::atoi(argv[2]);
        if (eq == nullptr || i < 0 || i >= gModel->numParts()) {
            std::fprintf(stderr, "--part %s: <i>=<value>, i below %d\n", argv[2], gModel->numParts());
            return 2;
        }
        gParts.emplace_back(i, std::atof(eq + 1));
        argc -= 2;
        argv += 2;
    }
    if (argc < 2) { std::fprintf(stderr, "usage: see the top of tools/phasetool.cpp\n"); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "models") return listModels();
    if (cmd == "op") return op();
    if (cmd == "lfo" && argc >= 6)
        return lfo(std::atof(argv[2]), argv[3], std::atof(argv[4]), argv[5], argc >= 7 ? std::atoi(argv[6]) : 0);
    const bool nocomp = args::takeLast(argc, argv, "nocomp");
    if (cmd == "tran" && argc >= 10)
        return tran(argv[2], std::atof(argv[3]), std::atoi(argv[4]), argv[5], std::atof(argv[6]), std::atof(argv[7]),
                    std::atof(argv[8]), argv[9], !nocomp);
    if (cmd == "response" && argc >= 6) return response(std::atof(argv[2]), std::atoi(argv[3]), argv[4], argv[5]);
    if (cmd == "render" && argc >= 7)
        return render(argv[2], argv[3], argv[4], argv[5], std::atoi(argv[6]), argc >= 8 ? std::atof(argv[7]) : 1.0,
                      argc >= 9 ? std::atoi(argv[8]) : 2);
    if (cmd == "loudness") return loudness(argc >= 3 ? std::atof(argv[2]) : 0.25);
    if (cmd == "bench") return benchmark(argc >= 3 ? std::atoi(argv[2]) : 5, !modelGiven);
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
