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
//   bench <fs>
//       CPU cost of 10 s of audio (single coil, 0.5 V input).
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

#include "Fuzz.h"
#include "models/Models.h"

using namespace fuzz;

namespace {
constexpr double kPi = std::numbers::pi;

const FuzzModel* gModel = nullptr;

Source parseSource(const std::string& s) {
    if (s == "line") return Source::Line;
    if (s == "single") return Source::SingleCoil;
    if (s == "humbucker") return Source::Humbucker;
    std::fprintf(stderr, "unknown source %s\n", s.c_str());
    std::exit(2);
}

std::vector<double> parseList(const std::string& s) {
    std::vector<double> v;
    std::stringstream ss(s);
    for (std::string item; std::getline(ss, item, ',');) v.push_back(std::atof(item.c_str()));
    return v;
}

// <pots>: the knobs' positions, then the guitar volume's.
Positions parsePositions(const std::string& s) {
    const std::vector<double> v = parseList(s);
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
    f.prepare(*gModel, fs, {.source = parseSource(source), .diCompensation = comp});
    FILE* fh = std::fopen(path, "w");
    std::fprintf(fh, "t,vin,vout\n");
    const int n = (int)(secs * fs);
    int maxIt = 0;
    long sumIt = 0;
    for (int k = 0; k < n; ++k) {
        const double t = k / fs;
        const double vin = amp * std::sin(2.0 * kPi * freq * t);
        std::fprintf(fh, "%.9f,%.9f,%.9f\n", t, vin, f.process(vin));
        maxIt = std::max(maxIt, f.circuit().lastIterations());
        sumIt += f.circuit().lastIterations();
    }
    std::fclose(fh);
    std::printf("Newton iterations per sample: mean %.2f, max %d\n", (double)sumIt / n, maxIt);
    return 0;
}

int op() {
    Fuzz f;
    f.prepare(*gModel, 96000, {.source = Source::Line});
    const auto& v = f.circuit().dcNodeVoltages();
    for (size_t k = 1; k < v.size(); ++k) std::printf("node %zu: %.4f V\n", k, v[k]);
    return 0;
}

int bench(double fs) {
    Fuzz f;
    f.prepare(*gModel, fs, {.source = Source::SingleCoil});
    const int n = (int)(10 * fs);
    double sink = 0;
    long iters = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < n; ++k) {
        sink += f.process(0.5 * std::sin(2.0 * kPi * 196.0 * k / fs));
        iters += f.circuit().lastIterations();
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("10 s of audio at %.0f Hz (0.5 V input): %.3f s CPU = %.1f%% of one core, "
                "%.2f Newton iterations/sample (%g)\n",
                fs, secs, 100.0 * secs / 10.0, (double)iters / n, sink * 0);
    return 0;
}

// --- WAV in and out: PCM 16/24/32-bit or 32-bit float in, 32-bit float out, mixed to mono.

uint32_t le32(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint16_t le16(const unsigned char* p) { return (uint16_t)(p[0] | p[1] << 8); }

bool readWav(const char* path, std::vector<double>& out, double& fs) {
    FILE* fh = std::fopen(path, "rb");
    if (!fh) return false;
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, fh)) > 0;) d.insert(d.end(), buf, buf + n);
    std::fclose(fh);
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return false;
    int format = 0, channels = 0, bits = 0;
    for (size_t p = 12; p + 8 <= d.size();) {
        const uint32_t size = le32(&d[p + 4]);
        const unsigned char* c = &d[p + 8];
        if (p + 8 + size > d.size()) return false;
        if (!std::memcmp(&d[p], "fmt ", 4) && size >= 16) {
            format = le16(c);
            channels = le16(c + 2);
            fs = le32(c + 4);
            bits = le16(c + 14);
            if (format == 0xFFFE && size >= 26) format = le16(c + 24);  // extensible: the sub-format
        } else if (!std::memcmp(&d[p], "data", 4) && channels > 0) {
            const int bytes = bits / 8;
            const size_t frames = size / (size_t)(bytes * channels);
            out.assign(frames, 0.0);
            for (size_t f = 0; f < frames; ++f)
                for (int ch = 0; ch < channels; ++ch) {
                    const unsigned char* s = c + (f * channels + ch) * bytes;
                    double v = 0;
                    if (format == 3 && bits == 32) {
                        float x;
                        const uint32_t u = le32(s);
                        std::memcpy(&x, &u, 4);
                        v = x;
                    } else if (format == 1 && bits == 16) v = (int16_t)le16(s) / 32768.0;
                    else if (format == 1 && bits == 24)
                        v = (int32_t)((uint32_t)s[0] << 8 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 24) / 2147483648.0;
                    else if (format == 1 && bits == 32) v = (int32_t)le32(s) / 2147483648.0;
                    else return false;
                    out[f] += v / channels;
                }
            return true;
        }
        p += 8 + size + (size & 1);
    }
    return false;
}

void put32(FILE* fh, uint32_t v) { const unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)}; std::fwrite(b, 1, 4, fh); }
void put16(FILE* fh, uint16_t v) { const unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)}; std::fwrite(b, 1, 2, fh); }

bool writeWav(const char* path, const std::vector<double>& x, double fs) {
    FILE* fh = std::fopen(path, "wb");
    if (!fh) return false;
    const uint32_t bytes = (uint32_t)x.size() * 4;
    std::fwrite("RIFF", 1, 4, fh); put32(fh, 36 + bytes); std::fwrite("WAVEfmt ", 1, 8, fh);
    put32(fh, 16); put16(fh, 3); put16(fh, 1); put32(fh, (uint32_t)fs); put32(fh, (uint32_t)fs * 4); put16(fh, 4); put16(fh, 32);
    std::fwrite("data", 1, 4, fh); put32(fh, bytes);
    for (const double v : x) {
        const float f = (float)v;
        uint32_t u;
        std::memcpy(&u, &f, 4);
        put32(fh, u);
    }
    std::fclose(fh);
    return true;
}

// Windowed-sinc low-pass for integer up- and downsampling: cut-off at 0.45 of the base rate.
std::vector<double> lowpass(int factor) {
    const int half = 32 * factor;
    std::vector<double> h(2 * half + 1);
    const double fc = 0.45 / factor;  // cycles per sample at the high rate
    for (int n = -half; n <= half; ++n) {
        const double s = n == 0 ? 2 * fc : std::sin(2 * kPi * fc * n) / (kPi * n);
        const double w = 0.42 + 0.5 * std::cos(kPi * n / half) + 0.08 * std::cos(2 * kPi * n / half);  // Blackman
        h[(size_t)(n + half)] = s * w;
    }
    return h;
}

int render(const char* in, const char* out, const std::string& source, const std::string& knobs, double guitarVolume,
           double volts, int factor) {
    std::vector<double> x;
    double fs = 0;
    if (!readWav(in, x, fs)) { std::fprintf(stderr, "cannot read %s (PCM or float WAV)\n", in); return 1; }
    const std::vector<double> k = parseList(knobs);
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
    f.prepare(*gModel, fs * factor, {.source = parseSource(source)});
    f.setControls(rot, guitarVolume);
    // the knobs moved after the DC operating point was found: let the circuit settle
    for (int n = 0; n < (int)(0.5 * fs * factor); ++n) f.process(0.0);

    const std::vector<double> h = lowpass(factor);
    const int half = ((int)h.size() - 1) / 2;
    const size_t nHigh = x.size() * (size_t)factor;
    std::vector<double> up(nHigh, 0.0), y(nHigh);
    for (size_t n = 0; n < x.size(); ++n) up[n * (size_t)factor] = x[n] * volts * factor;
    std::vector<double> filtered(nHigh);
    auto convolve = [&](const std::vector<double>& a, size_t n) {
        double acc = 0;
        for (int j = -half; j <= half; ++j) {
            const long m = (long)n - j;
            if (m >= 0 && m < (long)a.size()) acc += h[(size_t)(j + half)] * a[(size_t)m];
        }
        return acc;
    };
    for (size_t n = 0; n < nHigh; ++n) filtered[n] = factor > 1 ? convolve(up, n) : up[n];
    for (size_t n = 0; n < nHigh; ++n) y[n] = f.process(filtered[n]);
    std::vector<double> result(x.size());
    for (size_t n = 0; n < x.size(); ++n) result[n] = factor > 1 ? convolve(y, n * (size_t)factor) : y[n];
    double peak = 0;
    for (const double v : result) peak = std::max(peak, std::abs(v));
    std::printf("%zu samples at %.0f Hz (circuit at %.0f Hz), output peak %.3f V\n", x.size(), fs, fs * factor, peak);
    return writeWav(out, result, fs) ? 0 : 1;
}
}  // namespace

int main(int argc, char** argv) {
    gModel = models::all()[0];
    if (argc >= 3 && std::strcmp(argv[1], "--model") == 0) {
        gModel = models::find(argv[2]);
        if (gModel == nullptr) { std::fprintf(stderr, "unknown model %s (see: fuzztool models)\n", argv[2]); return 2; }
        argc -= 2;
        argv += 2;
    }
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
    const bool nocomp = std::strcmp(argv[argc - 1], "nocomp") == 0;
    if (cmd == "tran" && argc >= 9)
        return tran(argv[2], std::atof(argv[3]), argv[4], std::atof(argv[5]), std::atof(argv[6]), std::atof(argv[7]),
                    argv[8], !nocomp);
    if (cmd == "render" && argc >= 7)
        return render(argv[2], argv[3], argv[4], argv[5], std::atof(argv[6]), argc >= 8 ? std::atof(argv[7]) : 1.0,
                      argc >= 9 ? std::atoi(argv[8]) : 4);
    if (cmd == "bench" && argc >= 3) return bench(std::atof(argv[2]));
    if (cmd == "op") return op();
    std::fprintf(stderr, "bad arguments\n");
    return 2;
}
