// Light in a circuit: an incandescent lamp, and the photocells (LDRs) it lights; a vactrol, an
// LED and a photocell sealed together. The lamp's filament is a DKCircuit conductance its own
// current heats; each photocell is one whose value follows the light, with its own lag. Stepped
// once a sample, by whoever runs the circuits.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "Pow.h"

namespace pedal {

// A tungsten-filament lamp at its rating, and how fast it follows its power.
struct LampParams {
    double volts = 12.0, amps = 0.04;  // rated
    double kelvin = 2400.0;            // filament temperature at the rating
    double tau = 0.02;                 // thermal time constant at the rating (s)
};

// The filament's temperature T: heated by its power, cooled by radiation (T^4, to a room at
// 300 K), with the heat capacity that gives `tau` at the rating, so it is slower when dim. Its
// resistance goes as T^1.2 (tungsten); its light as a CdS cell sees it is Wien's law at the
// cell's 550 nm peak, exp(-c2 / (550 nm T)), 1 at the rating: a dim filament (1500 K) gives
// a thousandth of it.
class Lamp {
public:
    void prepare(const LampParams& p, double sampleRate) {
        hotOhms = p.volts / p.amps;
        ratedWatts = p.volts * p.amps;
        tr = p.kelvin;
        span = std::pow(tr, 4) - std::pow(kRoom, 4);
        heat = p.tau * 4.0 * ratedWatts * std::pow(tr, 3) / span;  // J/K
        dt = 1.0 / sampleRate;
        t = kRoom;
    }
    // The temperature `watts` keep it at.
    void settle(double watts) {
        t = std::pow(std::max(watts, 0.0) / ratedWatts * span + std::pow(kRoom, 4), 0.25);
    }
    // One sample at `watts` (explicit Euler: its time constants are thousands of samples).
    void step(double watts) {
        const double lost = ratedWatts * (std::pow(t, 4) - std::pow(kRoom, 4)) / span;
        t = std::max(kRoom, t + (watts - lost) * dt / heat);
    }
    double ohms() const { return hotOhms * std::pow(t / tr, 1.2); }
    double light() const { return std::exp(kWien / tr - kWien / t); }
    double kelvin() const { return t; }

private:
    static constexpr double kRoom = 300.0;
    static constexpr double kWien = 0.014388 / 550e-9;  // c2 / lambda (K)
    double hotOhms = 300.0, ratedWatts = 0.48, tr = 2400.0, span = 1.0, heat = 1.0, dt = 1.0, t = kRoom;
};

// A cadmium-sulphide photocell: its resistance in steady light, as a power of the light, in
// parallel with its dark resistance; and its lag, a time constant for the light rising
// (attack) and a slower one for it falling (release), on its conductance.
struct PhotocellParams {
    double ohms = 10e3;      // settled, at light 1 (the lamp at its rating)
    double gamma = 0.8;      // resistance ~ light^-gamma
    double darkOhms = 20e6;  // in the dark
    double attack = 0.005;   // s
    double release = 0.05;   // s
};

class Photocell {
public:
    void prepare(const PhotocellParams& p, double sampleRate) {
        q = p;
        attack = 1.0 - std::exp(-1.0 / (p.attack * sampleRate));
        release = 1.0 - std::exp(-1.0 / (p.release * sampleRate));
    }
    void settle(double light) { g = target(light); }
    void step(double light) { stepTo(target(light)); }
    // One sample towards a settled conductance.
    void stepTo(double to) { g += (to - g) * (to > g ? attack : release); }
    double conductance() const { return g; }
    // The settled conductance in this light.
    double target(double light) const { return targetAt(std::pow(std::max(light, 0.0), q.gamma)); }
    // The same, from the light to the power gamma().
    double targetAt(double power) const { return 1.0 / q.darkOhms + power / q.ohms; }
    double gamma() const { return q.gamma; }

private:
    PhotocellParams q;
    double attack = 1.0, release = 1.0, g = 1e-7;
};

#if PEDALLAB_EXP4
inline const bool kFourPowers = detail::hasExp4();

// x to the powers a, b, c and d at once: std::pow()'s numbers.
__attribute__((target("avx2,fma"))) static inline std::array<double, 4> powersOf(double x, double a, double b, double c, double d) {
    const __m256d powers = detail::pow4(_mm256_set1_pd(x), _mm256_setr_pd(a, b, c, d));
    return {powers[0], powers[1], powers[2], powers[3]};
}
#endif

// One sample of four photocells in the same light: step() of each, their powers of it at once where the CPU can.
inline void stepFour(Photocell& a, Photocell& b, Photocell& c, Photocell& d, double light) {
#if PEDALLAB_EXP4
    if (kFourPowers) {
        const auto powers = powersOf(std::max(light, 0.0), a.gamma(), b.gamma(), c.gamma(), d.gamma());
        a.stepTo(a.targetAt(powers[0]));
        b.stepTo(b.targetAt(powers[1]));
        c.stepTo(c.targetAt(powers[2]));
        d.stepTo(d.targetAt(powers[3]));
        return;
    }
#endif
    for (Photocell* cell : {&a, &b, &c, &d}) cell->step(light);
}

// A vactrol's photocell (the VTL5C1: a CdSe cell lit by an LED in one sealed package), driven
// by the LED's current I. Its conductance g is the carriers the light frees, less those that
// recombine, alone (g / tau) and in pairs (beta g^2):
//   dg/dt = G - g / tau - beta g^2,   G = sens (I / 1 mA)^m
// in parallel with its dark conductance. The pairs make a bright cell let go fast at first and
// light up faster in more light, and they bend its resistance against the current: steady,
// R ~ I^-m in dim light, I^-m/2 in bright. Conductances in siemens.
//
// With traps (trapRate > 0), h of them full (in siemens too, trapFill at most): they catch
// carriers as the cell lights up, and let them go, each after trapHold on average, so a cell gone
// dark keeps a slow tail:
//   dh/dt = trapRate g (1 - h / trapFill) - h / trapHold,   taken from dg/dt
// Steady, what they catch they let go: they change the times, not the settled resistance.
struct VactrolParams {
    double sens = 0.01;      // G at 1 mA (S/s)
    double m = 1.8;          // G ~ I^m
    double tau = 5e-3;       // single recombination (s)
    double beta = 1e5;       // pair recombination (1 / (S s))
    double darkOhms = 50e6;  // in the dark
    double trapRate = 0.0;   // 1/s; 0: no traps
    double trapFill = 1e-4;  // S
    double trapHold = 0.01;  // s

    // The generation at 1 mA (sens) that settles the cell at `ohms` there.
    double sensFor(double ohms) const {
        const double g = 1.0 / ohms - 1.0 / darkOhms;
        return g / tau + beta * g * g;
    }
};

class VactrolCell {
public:
    void prepare(const VactrolParams& p, double sampleRate) {
        q = p;
        dt = 1.0 / sampleRate;
        g = h = 0.0;
    }
    // Steady at this current: g / tau + beta g^2 = G.
    void settle(double amps) {
        g = steady(generation(amps));
        h = q.trapRate > 0.0 ? q.trapRate * g / (q.trapRate * g / q.trapFill + 1.0 / q.trapHold) : 0.0;
    }
    // One sample at this current: Heun's method (its rates are a hundred samples and more).
    void step(double amps) {
        const double G = generation(amps);
        if (q.trapRate > 0.0) {
            const double c0 = caught(g, h), r0 = rate(G, g) - c0;
            const double g1 = std::max(0.0, g + dt * r0), c1 = caught(g1, h + dt * c0);
            g = std::max(0.0, g + 0.5 * dt * (r0 + rate(G, g1) - c1));
            h += 0.5 * dt * (c0 + c1);
            return;
        }
        const double d0 = rate(G, g), g1 = std::max(0.0, g + dt * d0);
        g = std::max(0.0, g + 0.5 * dt * (d0 + rate(G, g1)));
    }
    double conductance() const { return g + 1.0 / q.darkOhms; }

private:
    double generation(double amps) const { return amps > 0.0 ? q.sens * std::pow(amps / 1e-3, q.m) : 0.0; }
    double steady(double G) const {
        const double a = 1.0 / q.tau;
        return 2.0 * G / (a + std::sqrt(a * a + 4.0 * q.beta * G));
    }
    double rate(double G, double gg) const { return G - gg / q.tau - q.beta * gg * gg; }
    double caught(double gg, double hh) const { return q.trapRate * gg * (1.0 - hh / q.trapFill) - hh / q.trapHold; }

    VactrolParams q;
    double dt = 1.0, g = 0.0, h = 0.0;
};

}  // namespace pedal
