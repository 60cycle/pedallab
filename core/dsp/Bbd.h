// A bucket-brigade delay line (BBD): the chip of the analog echoes, choruses and flangers.
//
// Its input is sampled once per clock period and handed from capacitor to capacitor, two stages a
// period, so stages / 2 samples are under way and the delay is stages / (2 fcp). Its two outputs
// take turns, half a period each, and together hold every sample for a whole one: a staircase,
// whose images round the clock's multiples the pedal's filters take out (and whose aliases, folded
// when the input was sampled, nothing can). All of that is in here, at the clock's own instants,
// which fall anywhere between the simulation's samples:
//  - the input at a clock edge is read off a cubic through the simulation's samples round it;
//  - the output's steps are band-limited: each is a cubic B-spline's integral instead of a jump, so
//    what the staircase has above half the simulation's rate does not fold into the audio. That is
//    -0.1 dB at 4 kHz and 96 kHz, and the images alias at under -100 dB.
// Both cost latency, four simulation samples in all: nothing to a delay of milliseconds.
//
// The chip itself: a gain, a transfer curve that bends and then limits at both ends, and what each
// transfer leaves behind (it dulls the highest samples a little: `smear`). No clock feedthrough
// (the two outputs' cancels in a pedal whose balance is trimmed) and no hiss.
//
// Used outside the circuit solver: a pedal's circuit ends at the chip's input pin, which draws
// nothing, and starts again at its output, a voltage behind outputOhms.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pedal {

struct BbdParams {
    int stages = 4096;
    double centre = 7.1;  // the input voltage in the middle of its range, where a pedal biases it (V)
    double swing = 2.7;   // it limits this far from there, either way (V)
    double bend = 0.005;  // the transfer curve's second-order term (1/V): the even harmonics
    double gain = 1.17;   // insertion gain, unloaded
    double rest = 5.3;    // the output's voltage with the input at the centre (V)
    double smear = 0.034; // the share of a sample left in the one behind it, and in the one ahead
    double outputOhms = 5e3;  // of the outputs' followers
};

// Matsushita's MN3005 (4096 stages) on a supply of `volts`, its lower end at `low`, from its data sheet's
// curves: at 15 V its transfer curve (V_O against V_I), distortion against level (0.18 % at 0.45 V,
// 0.3 % at 1 V, 0.65 % at 1.6 V RMS, 2.5 % at 1.85), gain against load and response against
// clock; below that, the input for 2.5 % distortion and the gain against the supply.
constexpr BbdParams mn3005(double volts, double low = 0.0) {
    const double swing = 2.7 - 0.257 * (15.0 - volts);
    return {.stages = 4096,
            .centre = low + 0.473 * volts,
            .swing = swing,
            .bend = 0.0135 / swing,
            .gain = 1.17 - 0.026 * (15.0 - volts),
            .rest = low + 0.35 * volts};
}

// Copyable: its line is as long as its stages, set by prepare(). process() does not allocate.
class BucketBrigade {
public:
    // Starts full of `volts`, what its input is at rest, with the clock at a sampling edge.
    void prepare(const BbdParams& params, double sampleRate, double volts) {
        p = params;
        fs = sampleRate;
        line.assign((size_t)(p.stages / 2), transfer(volts));
        next = 0;
        phase = 0.0;
        in.fill(volts);
        level = last = line[0];
        steps.fill(0.0);
    }

    // The output's voltage (behind outputOhms) for the coming simulation sample. It is known before
    // that sample's input is, so a pedal's circuit after the chip can run before the one ahead of it.
    double output() const { return level + steps[0]; }

    // One simulation sample: the input pin's voltage, with the clock at `hz` since the last.
    void process(double vin, double hz) {
        steps = {steps[1], steps[2], steps[3], 0.0};
        in = {vin, in[0], in[1], in[2]};
        const double turn = hz / fs;
        for (phase += turn; phase >= 1.0;) {
            phase -= 1.0;
            clock(phase / turn);
        }
    }

    // What its input voltage v becomes at the output, however much later.
    double transfer(double v) const {
        const double x = v - p.centre, u = x / p.swing, u2 = u * u, u4 = u2 * u2;
        return p.rest + p.gain * x * (1.0 + p.bend * x) / std::pow(1.0 + u4 * u4 * u4, 1.0 / 12.0);
    }

private:
    // A clock edge, `ago` simulation samples before the current one (0..1).
    void clock(double ago) {
        // the input a sample before that, between in[1] and in[2] (Lagrange, through all four)
        const double a = ago, b = 1.0 + a, c = 1.0 - a, d = 2.0 - a;
        const double v = -a * c * d / 6.0 * in[0] + b * c * d / 2.0 * in[1] + b * a * d / 2.0 * in[2] - b * a * c / 6.0 * in[3];
        const double now = line[(size_t)next];
        line[(size_t)next] = transfer(v);
        next = next + 1 < (int)line.size() ? next + 1 : 0;
        const double held = now + p.smear * (last - 2.0 * now + line[(size_t)next]);
        last = now;
        const double step = held - level;
        level = held;
        // the step as the B-spline's integral, over this sample and the next three
        const double a2 = a * a, a3 = a2 * a, a4 = a2 * a2, c2 = c * c;
        steps[0] += step * (a4 / 24.0 - 1.0);
        steps[1] += step * ((1.0 + 4.0 * a + 6.0 * a2 + 4.0 * a3 - 3.0 * a4) / 24.0 - 1.0);
        steps[2] += step * (-(1.0 + 4.0 * c + 6.0 * c2 + 4.0 * c2 * c - 3.0 * c2 * c2) / 24.0);
        steps[3] += step * (-c2 * c2 / 24.0);
    }

    BbdParams p;
    double fs = 96000.0;
    std::vector<double> line;  // the samples under way, `next` the one to come out
    int next = 0;
    double phase = 0.0;             // of the clock, in periods since its last sampling edge
    std::array<double, 4> in{};     // the input at the last four samples, the newest first
    double level = 0.0, last = 0.0; // the staircase now; the sample before, as it was stored
    std::array<double, 4> steps{};  // what the band-limited steps still differ from it, now and next
};

}  // namespace pedal
