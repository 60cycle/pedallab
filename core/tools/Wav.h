// What the labs' offline tools (fuzztool, phasetool, comptool) share to render a recording through a
// circuit: WAV in and out (PCM 16/24/32-bit or 32-bit float in, mixed to mono; 32-bit float
// out) and integer oversampling around a per-sample process. No framework dependencies.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <vector>

namespace wav {

inline uint32_t le32(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
inline uint16_t le16(const unsigned char* p) { return (uint16_t)(p[0] | p[1] << 8); }

inline bool read(const char* path, std::vector<double>& out, double& fs) {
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

inline void put32(FILE* fh, uint32_t v) {
    const unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    std::fwrite(b, 1, 4, fh);
}
inline void put16(FILE* fh, uint16_t v) {
    const unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)};
    std::fwrite(b, 1, 2, fh);
}

// 32-bit float, mono, at fs; false if the file can't be opened or written.
inline bool write(const char* path, const std::vector<double>& x, double fs) {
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
    const bool failed = std::ferror(fh) != 0;
    return std::fclose(fh) == 0 && !failed;
}

// Windowed-sinc low-pass for integer up- and downsampling: cut-off at 0.45 of the base rate.
inline std::vector<double> lowpass(int factor) {
    constexpr double kPi = std::numbers::pi;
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

// `process` (a sample in, a sample out) run on x at `factor` times its rate, scaled by `gain`
// on the way in: upsampled, processed, downsampled back.
template <typename Process>
std::vector<double> oversampled(const std::vector<double>& x, int factor, double gain, Process&& process) {
    factor = std::max(1, factor);
    const std::vector<double> h = lowpass(factor);
    const int half = ((int)h.size() - 1) / 2;
    const size_t nHigh = x.size() * (size_t)factor;
    std::vector<double> up(nHigh, 0.0), y(nHigh);
    for (size_t n = 0; n < x.size(); ++n) up[n * (size_t)factor] = x[n] * gain * factor;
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
    for (size_t n = 0; n < nHigh; ++n) y[n] = process(filtered[n]);
    std::vector<double> result(x.size());
    for (size_t n = 0; n < x.size(); ++n) result[n] = factor > 1 ? convolve(y, n * (size_t)factor) : y[n];
    return result;
}

}  // namespace wav
