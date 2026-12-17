// Loudness for the offline tools: a riff of plucked notes to play through a model, and its
// K-weighted level (ITU-R BS.1770, without gating), to match the models' levels
// (wahtool loudness, phasetool loudness, fuzztool loudness).
#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <vector>

namespace lufs {

inline constexpr double kPi = std::numbers::pi;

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
inline std::vector<double> guitarRiff(double fs) {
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

inline double kLoudnessDb(const std::vector<double>& x, double fs) {
    KWeight kw(fs);
    double sum = 0.0;
    for (const double v : x) { const double k = kw.process(v); sum += k * k; }
    return 10.0 * std::log10(sum / (double)x.size() + 1e-30);
}

// The riff at `peakVolts`, what every model is compared with: the dry signal as the plugin
// passes it, which is what the DI recording holds.
struct Reference {
    double fs;
    std::vector<double> riff;
    double dryDb;

    Reference(double sampleRate, double peakVolts) : fs(sampleRate), riff(guitarRiff(sampleRate)) {
        for (double& v : riff) v *= peakVolts;
        dryDb = kLoudnessDb(riff, fs);
    }

    // The loudness of `y`, the riff played through a model at `fs`, in dB relative to the dry signal.
    double levelDb(const std::vector<double>& y) const { return kLoudnessDb(y, fs) - dryDb; }

    // The same, `process` (one sample in, one out) playing the riff at `fs` after 0.2 s of
    // silence to settle.
    template <class Process>
    double playedDb(Process&& process) const {
        for (int n = 0; n < (int)(0.2 * fs); ++n) process(0.0);
        std::vector<double> y(riff.size());
        for (size_t n = 0; n < riff.size(); ++n) y[n] = process(riff[n]);
        return levelDb(y);
    }
};

}  // namespace lufs
