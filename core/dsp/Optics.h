// Light in a circuit: an incandescent lamp, and the photocells (LDRs) it lights. The lamp's
// filament is a DKCircuit conductance its own current heats; each photocell is one whose value
// follows the light, with its own lag. Stepped once a sample, by whoever runs the circuits.
#pragma once

#include <algorithm>
#include <cmath>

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
    void step(double light) {
        const double to = target(light);
        g += (to - g) * (to > g ? attack : release);
    }
    double conductance() const { return g; }
    double ohms() const { return 1.0 / g; }
    // The settled conductance in this light.
    double target(double light) const { return 1.0 / q.darkOhms + std::pow(std::max(light, 0.0), q.gamma) / q.ohms; }

private:
    PhotocellParams q;
    double attack = 1.0, release = 1.0, g = 1e-7;
};

}  // namespace pedal
