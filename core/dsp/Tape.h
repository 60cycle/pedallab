// Magnetic tape between two heads: the delay of the tape echoes. The record head's current
// magnetizes the tape, the tape carries it to the play head, whose winding gives the rate at which
// the flux in it changes.
//
// Everything is kept where it is on the tape, not when it was recorded. Each sample is laid down
// at its own place, the record head's at that moment, and the play head reads the place that is
// over it now. So the tape's uneven speed and a record head that slides as TIME is turned bend the
// pitch as they do on the machine: what is under way keeps the length it was recorded at.
//
//  - Recording: with a bias the tape has no memory of its own, it follows its anhysteretic curve,
//    Langevin's: straight for small currents, bending to saturation alike on both sides (odd
//    harmonics). The bias itself is not simulated, nor what little it leaves: hysteresis.
//  - Playing: short waves are lost, to the distance between tape and head, to the depth of the
//    coating and to the head's gap (Wallace 1951: exp(-k d), (1 - exp(-k c)) / (k c), sin(k g/2) /
//    (k g/2), k = 2 pi / wavelength). Their product, times the slope of the magnetization, is one
//    short filter along the tape, in closed form, read off between the samples: no interpolation
//    of its own to blur anything.
//  - The transport: once a turn of the pinch roller, once of the capstan, and a slow wander.
//
// No hiss, no dropouts, no splice. Used outside the circuit solver, as BucketBrigade (Bbd.h): the
// circuit ends at the record head's current and starts again at the play head's voltage.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace pedal {

struct TapeParams {
    double speed = 0.2032;      // m/s
    // What the play head loses (m). `spacing` stands for the recording's own losses too.
    double gap = 2.54e-6, coating = 10e-6, spacing = 5.22e-6;
    // The heads and the tape together: `volts` RMS out of the play head for `amps` RMS into the
    // record head at 1 kHz and `measured` m/s, which is 12 dB below what the tape can give.
    double amps = 75e-6, volts = 3.4e-3, measured = 0.1905;
    double headroom = 1.0;      // the current that saturates it, against that
    // How far the speed strays with setWear(1), a fraction of it: at the pinch roller's rate and
    // the capstan's (Hz), peak; and its wander, RMS. 0.3 % RMS in all.
    double roller = 3.4e-3, rollerHz = 3.5, capstan = 2.0e-3, capstanHz = 22.0, wander = 1.0e-3;
};

// Copyable; prepare() allocates, process() does not.
class Tape {
public:
    // Starts with a blank tape, the heads `delay` seconds apart at its nominal speed, at most
    // `longest`.
    void prepare(const TapeParams& params, double sampleRate, double delay, double longest) {
        p = params;
        fs = sampleRate;
        distance = target = delay * fs;
        makeHead();
        int size = 1;
        while (size < (int)(1.3 * longest * fs) + 4 * half) size *= 2;
        mask = size - 1;
        flux.assign((size_t)(size + 2 * half), 0.0f);
        place.resize((size_t)size);
        for (int k = 0; k < size; ++k) place[(size_t)k] = k - size + distance;
        written = size;
        reading = size - (std::int64_t)std::floor(distance) - 2;
        here = 0.0;
        speed = 1.0;
        speedStep = drift = emf = 0.0;
        rollerTurn = 0.0;
        capstanTurn = 0.25;
        noise = 0x9E3779B9u;
        count = 0;
    }

    // Where the record head is to go: the delay it gives at the tape's nominal speed (s). It slides
    // there, as fast as a hand moves it.
    void setDelay(double seconds) { target = seconds * fs; }
    double delaySeconds() const { return distance / fs; }
    double speedNow() const { return speed; }  // against the nominal
    // How uneven the transport is: 0 a perfect one, 1 TapeParams' figures.
    void setWear(double amount) { wear = amount; }

    // The play head's voltage for the coming sample: known before that sample's input is.
    double output() const { return emf; }

    // One sample: the record head's current (A).
    void process(double amps) {
        // The head never overtakes the tape: what it laid down stays in order.
        distance += std::clamp((target - distance) * kSlide / fs, -0.75, 3.0);
        const int at = (int)(written & mask);
        place[(size_t)at] = here + distance;
        const float m = (float)magnetization(amps);
        flux[(size_t)at] = m;
        if (at < 2 * half) flux[(size_t)(at + mask + 1)] = m;
        ++written;

        if (count == 0) turn();
        count = (count + 1) % kEvery;
        speed += speedStep;
        here += speed;
        while (placeOf(reading + 1) <= here) ++reading;
        const double from = placeOf(reading), length = placeOf(reading + 1) - from;
        emf = perSlope * speed / length * read((here - from) / length);
    }

    // The tape's magnetization by a current, as the current that would give as much on a tape
    // without an end: Langevin's curve, coth x - 1/x.
    double magnetization(double amps) const {
        const double knee = kKnee * p.amps * p.headroom, x = amps / knee, size = std::abs(x);
        if (size < 0.03) return amps * (1.0 - x * x / 15.0);
        return 3.0 * knee * (1.0 / std::tanh(x) - 1.0 / x);
    }

    // What is left of a wave of `hz` at `metresPerSecond` between the tape and the winding.
    static double loss(const TapeParams& p, double hz, double metresPerSecond) {
        const double k = 2.0 * std::numbers::pi * hz / metresPerSecond;
        return std::exp(-k * p.spacing) * (1.0 - std::exp(-k * p.coating)) / (k * p.coating) *
               std::sin(k * p.gap / 2.0) / (k * p.gap / 2.0);
    }

private:
    static constexpr double kSlide = 25.0;  // the slide's approach (1/s)
    static constexpr int kEvery = 16;       // samples between two looks at the transport
    static constexpr int kPhases = 32;      // places between two samples, straight lines between them
    // The peak current, against TapeParams::amps, at which Langevin's x is 1. There the first
    // harmonic of a sine is a quarter (12 dB) of the most it can be, a square wave's 4/pi.
    static constexpr double kKnee = std::numbers::sqrt2;
    static constexpr double kFirst = 3.0 / std::numbers::pi;  // and this of a straight line's

    double placeOf(std::int64_t n) const { return place[(size_t)(n & mask)]; }

    // The play head's filter along the tape: the losses and the slope, for kPhases + 1 places
    // between two samples.
    void makeHead() {
        const double step = p.speed / fs;  // m
        half = ((int)std::ceil(kReach / step) + 3) / 4 * 4;
        const auto potential = [this](double u) {  // of a line of the coating's depth
            const double near = p.spacing, far = p.spacing + p.coating;
            return std::log((u * u + far * far) / (u * u + near * near)) / (2.0 * std::numbers::pi * p.coating);
        };
        head.resize((size_t)((kPhases + 1) * 2 * half));
        std::vector<double> row((size_t)(2 * half)), rest(row.size());
        for (int phase = 0; phase <= kPhases; ++phase) {
            // What the head feels beyond kReach, the bass, is given back so a slope of 1 reads as 1.
            double all = 0.0, given = 0.0;
            for (int k = 0; k < 2 * half; ++k) {
                const double away = (double)phase / kPhases - (k - half + 1), u = away * step;
                const double edge = std::clamp((std::abs(away) / half - 0.7) / 0.3, 0.0, 1.0);
                const double fade = 0.5 + 0.5 * std::cos(std::numbers::pi * edge);
                row[(size_t)k] = (potential(u + p.gap / 2.0) - potential(u - p.gap / 2.0)) / p.gap * step * step * fade;
                rest[(size_t)k] = away * fade;
                all += away * row[(size_t)k];
                given += away * rest[(size_t)k];
            }
            for (int k = 0; k < 2 * half; ++k)
                head[(size_t)(phase * 2 * half + k)] = (float)(row[(size_t)k] - (1.0 + all) / given * rest[(size_t)k]);
        }
        perSlope = p.volts * fs / (2.0 * std::numbers::pi * 1000.0 * loss(p, 1000.0, p.measured) * kFirst * p.amps);
    }

    // The slope of the flux in the head, per sample, `f` (0..1) past sample `reading`.
    double read(double f) const {
        const double at = f * kPhases;
        const int phase = std::min((int)at, kPhases - 1);
        const float between = (float)(at - phase);
        const float* a = head.data() + phase * 2 * half;
        const float* b = a + 2 * half;
        const float* m = flux.data() + ((reading - half + 1) & mask);
        float sum[4] = {};
        for (int k = 0; k < 2 * half; k += 4)
            for (int l = 0; l < 4; ++l) sum[l] += (a[k + l] + between * (b[k + l] - a[k + l])) * m[k + l];
        return (double)(sum[0] + sum[1]) + (double)(sum[2] + sum[3]);
    }

    // The transport's speed kEvery samples from now, and the way there.
    void turn() {
        const double seconds = kEvery / fs;
        rollerTurn += p.rollerHz * seconds;
        capstanTurn += p.capstanHz * seconds;
        rollerTurn -= std::floor(rollerTurn);
        capstanTurn -= std::floor(capstanTurn);
        noise ^= noise << 13;
        noise ^= noise >> 17;
        noise ^= noise << 5;
        const double white = std::numbers::sqrt3 * ((double)noise / 2147483648.0 - 1.0);  // RMS 1
        const double keep = std::exp(-2.0 * std::numbers::pi * kWanderHz * seconds);
        drift = keep * drift + std::sqrt(1.0 - keep * keep) * white;
        const double next = 1.0 + wear * (p.roller * std::sin(2.0 * std::numbers::pi * rollerTurn) +
                                          p.capstan * std::sin(2.0 * std::numbers::pi * capstanTurn) + p.wander * drift);
        speedStep = (next - speed) / kEvery;
    }

    static constexpr double kReach = 140e-6;  // how far to either side the head feels the tape (m)
    static constexpr double kWanderHz = 0.7;

    TapeParams p;
    double fs = 96000.0;
    std::vector<float> flux;     // along the tape, a ring; its start again behind its end
    std::vector<double> place;   // where each is, in samples of tape at its nominal speed
    std::vector<float> head;     // makeHead()
    int mask = 0, half = 0;
    std::int64_t written = 0, reading = 0;
    double perSlope = 0.0;       // volts
    double here = 0.0;           // the place over the play head
    double distance = 0.0, target = 0.0;  // between the heads, likewise
    double speed = 1.0, speedStep = 0.0, wear = 1.0;
    double rollerTurn = 0.0, capstanTurn = 0.0, drift = 0.0;
    std::uint32_t noise = 1;
    int count = 0;
    double emf = 0.0;
};

}  // namespace pedal
