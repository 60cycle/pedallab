// Offline checks of the wah DSP against the SPICE reference.
//
//   wahtool [--model <id>] <command> ...      (default model: the first in wahtool models)
//
//   models
//       Lists the model ids.
//   response <line|single|humbucker> <fs> <out.csv> [nocomp]
//       Small-signal frequency response at the 16 SPICE pot positions (impulse method).
//   tran <line|single|humbucker> <fs> <pot> <freq> <amp> <seconds> <out.csv> [nocomp]
//       Sine input from the DC operating point, pot at position <pot> (0..1);
//       writes time, vin, vout.
//   response
//       Resonant peak (Hz) at 11 pedal positions, heel to toe, for each pedal response.
//   voicing
//       For every model: resonant peak and its Q at heel / mid / toe for Q -1, 0, +1 and Range
//       -12, 0, +12 semitones (line source, 96 kHz), and whether the circuit stays stable;
//       then sweeps Q and Range while a note plays and reports the largest sample step.
//   stability
//       For the model (--model, or every model): which Q and Range settings oscillate, with
//       the model's own limits (rangeMin, qMax) switched off, at any of 11 pedal positions.
//       A map of Q -1..1 against Range -12..+12, and the limits that would keep it stable.
//   loudness [peak volts]
//       For every model: loudness of a plucked-guitar riff (single coil, DI-compensated, 0.25 V
//       peak by default) at 11 pedal positions, K-weighted (ITU-R BS.1770), and the mean over
//       the sweep against the first model's and the dry signal's: the trim that would
//       match it to the first, then the model's levelTrimDb and the difference left with it.
//   bench <fs>
//       CPU cost of 10 s of audio with the pedal sweeping.
//   op
//       DC operating point.
//
// Pot position t: the resistance from the wiper to the pot's end B, as a fraction
// (see pedal::Pot). The SPICE scripts sweep the same positions.
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <string>
#include <vector>

#include "Measure.h"
#include "Response.h"
#include "Wah.h"
#include "models/Models.h"

using namespace wah;

namespace {
constexpr double kPi = std::numbers::pi;

const WahModel* gModel = nullptr;

Source parseSource(const std::string& s) {
    if (s == "line") return Source::Line;
    if (s == "single") return Source::SingleCoil;
    if (s == "humbucker") return Source::Humbucker;
    std::fprintf(stderr, "unknown source %s\n", s.c_str());
    std::exit(2);
}

Wah make(double fs, const std::string& source, bool comp) {
    Wah w;
    w.prepare(*gModel, fs, {.source = parseSource(source), .diCompensation = comp});
    return w;
}

int response(const std::string& source, double fs, const char* path, bool comp) {
    const int nR = 16;
    const int N = 1 << 17;
    std::vector<double> freqs;
    for (double lf = std::log10(20.0); lf <= std::log10(20e3) + 1e-9; lf += 1.0 / 200) freqs.push_back(std::pow(10.0, lf));
    std::vector<std::vector<double>> db(nR, std::vector<double>(freqs.size()));
    std::vector<double> pots(nR);
    for (int k = 0; k < nR; ++k) {
        pots[k] = std::pow(10.0, -3.0 + k / 5.0);
        const std::vector<double> h =
            impulseResponse(*gModel, fs, {.source = parseSource(source), .diCompensation = comp}, pots[k], N);
        for (size_t f = 0; f < freqs.size(); ++f) {
            const double w = 2.0 * kPi * freqs[f] / fs;
            std::complex<double> acc = 0, rot = std::polar(1.0, -w), ph = 1.0;
            for (int n = 0; n < N; ++n) {
                acc += h[n] * ph;
                ph *= rot;
                if ((n & 1023) == 1023) ph /= std::abs(ph);
            }
            db[k][f] = 20.0 * std::log10(std::abs(acc));
        }
    }
    FILE* fh = std::fopen(path, "w");
    std::fprintf(fh, "freq_hz");
    for (double t : pots) std::fprintf(fh, ",pot_%.4g", t);
    std::fprintf(fh, "\n");
    for (size_t f = 0; f < freqs.size(); ++f) {
        std::fprintf(fh, "%.3f", freqs[f]);
        for (int k = 0; k < nR; ++k) std::fprintf(fh, ",%.4f", db[k][f]);
        std::fprintf(fh, "\n");
    }
    std::fclose(fh);
    return 0;
}

int tran(const std::string& source, double fs, double pot, double freq, double amp, double secs,
         const char* path, bool comp) {
    Wah w = make(fs, source, comp);
    w.setPot(pot);
    FILE* fh = std::fopen(path, "w");
    std::fprintf(fh, "t,vin,vout\n");
    const int n = (int)(secs * fs);
    int maxIt = 0;
    for (int k = 0; k < n; ++k) {
        const double t = k / fs;
        const double vin = amp * std::sin(2.0 * kPi * freq * t);
        std::fprintf(fh, "%.9f,%.9f,%.9f\n", t, vin, w.process(vin));
        maxIt = std::max(maxIt, w.circuit().lastIterations());
    }
    std::fclose(fh);
    std::printf("max Newton iterations per sample: %d\n", maxIt);
    return 0;
}

int voicing() {
    struct Setting { const char* name; double q, range; };
    const Setting settings[] = {{"stock", 0, 0}, {"Q -1", -1, 0}, {"Q +1", 1, 0}, {"Q +0.5", 0.5, 0},
                                {"range -12", 0, -12}, {"range +12", 0, 12}};
    int bad = 0;
    for (const WahModel* m : models::all()) {
        std::printf("%s (Q resistor %s)\n", m->name, m->qOhms > 0 ? "yes" : "none");
        for (const auto& st : settings) {
            std::printf("  %-10s", st.name);
            for (const double pedal : {0.0, 0.5, 1.0}) {
                const PeakInfo pk = measurePeak(*m, m->pedalToPot(pedal), {.q = st.q, .range = st.range});
                std::printf("  %6.0f Hz Q %5.1f%s", pk.hz, pk.q, pk.stable ? "" : " UNSTABLE");
                bad += !pk.stable;
            }
            std::printf("\n");
        }
        // moving the controls while a note plays: no blow-up, no big jumps
        Wah w;
        const double fs = 96000;
        w.prepare(*m, fs, {.source = Source::Line});
        double prev = 0, maxStep = 0, maxOut = 0;
        const int n = (int)(3 * fs);
        for (int k = 0; k < n; ++k) {
            const double t = (double)k / n;
            if (k % 8 == 0) w.setControls(m->pedalToPot(0.5), std::sin(2 * kPi * 1.3 * t), 12 * std::sin(2 * kPi * 0.7 * t));
            const double y = w.process(0.1 * std::sin(2 * kPi * 220.0 * k / fs));
            if (k > fs / 10) maxStep = std::max(maxStep, std::abs(y - prev));
            maxOut = std::max(maxOut, std::abs(y));
            prev = y;
        }
        const bool ok = std::isfinite(maxOut) && maxOut < 20;
        std::printf("  moving Q and range: max |out| %.2f V, max step %.3f V%s\n", maxOut, maxStep, ok ? "" : "  BAD");
        bad += !ok;
    }
    std::printf(bad ? "%d problems\n" : "all stable\n", bad);
    return bad ? 1 : 0;
}

int stability(bool all) {
    for (const WahModel* m0 : models::all()) {
        if (!all && m0 != gModel) continue;
        WahModel m = *m0;  // without its limits
        m.rangeMin = -12.0;
        m.qMax = nullptr;
        std::printf("%s: X = oscillates at some pedal position (Q rows, Range -12..+12 columns)\n", m.name);
        std::printf("   Q  ");
        for (int r = -12; r <= 12; ++r) std::printf("%c", r % 6 == 0 ? '|' : ' ');
        std::printf("\n");
        int lowestStableRange = -12;  // at stock Q: the lowest Range from which it is stable upwards
        for (int qi = 8; qi >= -8; --qi) {
            const double qv = qi / 8.0;
            std::printf("%+5.2f ", qv);
            for (int r = -12; r <= 12; ++r) {
                bool ok = true;
                for (int i = 0; i <= 10 && ok; ++i) ok = isStable(m, m.pedalToPot(i / 10.0), {.q = qv, .range = (double)r});
                std::printf("%c", ok ? '.' : 'X');
                if (qi == 0 && !ok) lowestStableRange = r + 1;
            }
            std::printf("\n");
            std::fflush(stdout);
        }
        std::printf("  stable at stock Q from Range %+d; model limits: rangeMin %+.0f%s\n\n", lowestStableRange,
                    m0->rangeMin, m0->qMax ? ", qMax(range) set" : "");
    }
    return 0;
}

// ITU-R BS.1770 K-weighting at any sample rate (high shelf, then high-pass), as libebur128.
struct KWeight {
    double b[2][3], a[2][3], z[2][2] = {};
    explicit KWeight(double fs) {
        double K = std::tan(kPi * 1681.974450955533 / fs), Q = 0.7071752369554196;
        const double vh = std::pow(10.0, 3.999843853973347 / 20.0), vb = std::pow(vh, 0.4996667741545416);
        double a0 = 1.0 + K / Q + K * K;
        b[0][0] = (vh + vb * K / Q + K * K) / a0; b[0][1] = 2.0 * (K * K - vh) / a0; b[0][2] = (vh - vb * K / Q + K * K) / a0;
        a[0][1] = 2.0 * (K * K - 1.0) / a0; a[0][2] = (1.0 - K / Q + K * K) / a0;
        K = std::tan(kPi * 38.13547087602444 / fs);
        Q = 0.5003270373238773;
        a0 = 1.0 + K / Q + K * K;
        b[1][0] = 1.0; b[1][1] = -2.0; b[1][2] = 1.0;
        a[1][1] = 2.0 * (K * K - 1.0) / a0; a[1][2] = (1.0 - K / Q + K * K) / a0;
    }
    double process(double x) {
        for (int s = 0; s < 2; ++s) {
            const double y = b[s][0] * x + z[s][0];
            z[s][0] = b[s][1] * x - a[s][1] * y + z[s][1];
            z[s][1] = b[s][2] * x - a[s][2] * y;
            x = y;
        }
        return x;
    }
};

// A riff of plucked notes (Karplus-Strong), E2 to E5, single notes and a few chords, peak 1.
std::vector<double> guitarRiff(double fs) {
    const double notes[][3] = {{40, 0, 0}, {47, 0, 0}, {52, 0, 0}, {55, 0, 0}, {59, 0, 0}, {64, 0, 0},
                               {40, 47, 52}, {45, 52, 57}, {67, 0, 0}, {69, 0, 0}, {72, 0, 0}, {76, 0, 0},
                               {50, 57, 62}, {62, 0, 0}, {57, 0, 0}, {43, 50, 55}};
    const int len = (int)(0.5 * fs);
    std::vector<double> y(std::size(notes) * (size_t)len, 0.0);
    unsigned rng = 12345;
    auto noise = [&] { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / double(1u << 24) * 2.0 - 1.0; };
    for (size_t k = 0; k < std::size(notes); ++k)
        for (const double midi : notes[k]) {
            if (midi <= 0) continue;
            const double hz = 440.0 * std::pow(2.0, (midi - 69.0) / 12.0);
            std::vector<double> line((size_t)std::lround(fs / hz));
            double lp = 0.0;
            for (double& v : line) v = lp += 0.5 * (noise() - lp);  // a softer pick than white noise
            size_t p = 0;
            for (int n = 0; n < len; ++n) {
                const size_t q = (p + 1) % line.size();
                const double v = line[p];
                line[p] = 0.4985 * (line[p] + line[q]);
                p = q;
                y[k * (size_t)len + (size_t)n] += v;
            }
        }
    double peak = 0.0;
    for (const double v : y) peak = std::max(peak, std::abs(v));
    for (double& v : y) v /= peak;
    return y;
}

double kLoudnessDb(const std::vector<double>& x, double fs) {
    KWeight kw(fs);
    double sum = 0.0;
    for (const double v : x) { const double k = kw.process(v); sum += k * k; }
    return 10.0 * std::log10(sum / (double)x.size() + 1e-30);
}

int loudness(double peakVolts) {
    const double fs = 96000;
    std::vector<double> riff = guitarRiff(fs);
    for (double& v : riff) v *= peakVolts;
    // the dry signal as the plugin passes it: what the DI recording holds
    const double dryDb = kLoudnessDb(riff, fs);
    std::printf("plucked riff, single coil (DI-compensated), %.2f V peak, K-weighted, dB relative to the dry signal\n",
                peakVolts);
    std::printf("%-20s", "pedal");
    for (int i = 0; i <= 10; ++i) std::printf("%6.1f", i / 10.0);
    std::printf("    mean  trim  (now, after now)\n");
    double first = 0.0;
    for (const WahModel* m : models::all()) {
        std::printf("%-20s", m->name);
        double mean = 0.0;
        for (int i = 0; i <= 10; ++i) {
            Wah w;
            w.prepare(*m, fs, {.source = Source::SingleCoil});
            w.setPedal(i / 10.0);
            for (int n = 0; n < (int)(0.2 * fs); ++n) w.process(0.0);
            std::vector<double> y(riff.size());
            for (size_t n = 0; n < riff.size(); ++n) y[n] = w.process(riff[n]);
            const double db = kLoudnessDb(y, fs) - dryDb;
            mean += db / 11.0;
            std::printf("%6.1f", db);
            std::fflush(stdout);
        }
        if (m == models::all()[0]) first = mean + m->levelTrimDb;
        std::printf("  %6.1f %+5.1f  (%+5.1f, %+5.1f)\n", mean, first - mean, m->levelTrimDb, mean + m->levelTrimDb - first);
    }
    return 0;
}

int bench(double fs) {
    Wah w = make(fs, "single", true);
    const int n = (int)(10 * fs);
    const int block = 16;
    double sink = 0;
    long iters = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < n; ++k) {
        if (k % block == 0) w.setPedal(0.5 + 0.5 * std::sin(2.0 * kPi * 2.0 * k / fs));  // 2 Hz rocking
        sink += w.process(0.5 * std::sin(2.0 * kPi * 196.0 * k / fs));
        iters += w.circuit().lastIterations();
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("10 s of audio at %.0f Hz (pedal moving, 0.5 V input): %.3f s CPU = %.1f%% of one core, "
                "%.2f Newton iterations/sample (%g)\n",
                fs, secs, 100.0 * secs / 10.0, (double)iters / n, sink * 0);
    return 0;
}

int op() {
    const Wah w = make(96000, "line", false);
    const auto& v = w.circuit().dcNodeVoltages();
    for (size_t k = 1; k < v.size(); ++k) std::printf("node %zu: %.4f V\n", k, v[k]);
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    gModel = models::all()[0];
    bool modelGiven = false;
    if (argc >= 3 && std::strcmp(argv[1], "--model") == 0) {
        modelGiven = true;
        gModel = models::find(argv[2]);
        if (gModel == nullptr) { std::fprintf(stderr, "unknown model %s (see: wahtool models)\n", argv[2]); return 2; }
        argc -= 2;
        argv += 2;
    }
    if (argc < 2) { std::fprintf(stderr, "usage: see the top of tools/wahtool.cpp\n"); return 2; }
    const std::string cmd = argv[1];
    if (cmd == "models") {
        for (const WahModel* m : models::all()) std::printf("%s\t%s\n", m->id, m->name);
        return 0;
    }
    const bool nocomp = std::strcmp(argv[argc - 1], "nocomp") == 0;
    if (cmd == "response" && argc >= 5) return response(argv[2], std::atof(argv[3]), argv[4], !nocomp);
    if (cmd == "tran" && argc >= 9)
        return tran(argv[2], std::atof(argv[3]), std::atof(argv[4]), std::atof(argv[5]), std::atof(argv[6]),
                    std::atof(argv[7]), argv[8], !nocomp);
    if (cmd == "response") {
        const char* names[] = {"original", "even", "linear", "fastheel", "fasttoe"};
        std::printf("%-10s", "pedal");
        for (int i = 0; i <= 10; ++i) std::printf("%7.1f", i / 10.0);
        std::printf("\n");
        for (int r = 0; r < kNumResponses; ++r) {
            std::printf("%-10s", names[r]);
            for (int i = 0; i <= 10; ++i)
                std::printf("%7.0f", gModel->peakHzAt(pedalToPot(*gModel, (Response)r, i / 10.0)));
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "loudness") return loudness(argc >= 3 ? std::atof(argv[2]) : 0.25);
    if (cmd == "bench" && argc >= 3) return bench(std::atof(argv[2]));
    if (cmd == "op") return op();
    if (cmd == "voicing") return voicing();
    if (cmd == "stability") return stability(!modelGiven);
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
