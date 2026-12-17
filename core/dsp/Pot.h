// Potentiometers in a DKCircuit netlist, and the tapers that turn a knob into a pot position.
#pragma once

#include <algorithm>
#include <cmath>

#include "DKCircuit.h"

namespace pedal {

// A potentiometer: two variable resistors meeting at the wiper. Its position t (0..1) is the
// resistance between the wiper and end B, as a fraction of the whole track: end B gets
// t * ohms, end A the rest.
struct Pot {
    int wiperToA = -1, wiperToB = -1;  // resistor ids in the DKCircuit; -1: that half is not there
    int gangToA = -1;                  // a dual rheostat's second track (addDualRheostat)
};

inline Pot addPot(DKCircuit& dk, int endA, int wiper, int endB, double ohms) {
    Pot p;
    p.wiperToA = dk.addResistor(wiper, endA, ohms / 2, true);
    p.wiperToB = dk.addResistor(wiper, endB, ohms / 2, true);
    return p;
}

// A pot with end B unconnected (or tied to the wiper): a variable resistor of (1 - t) * ohms,
// from end A to the wiper.
inline Pot addRheostatToA(DKCircuit& dk, int endA, int wiper, double ohms) {
    Pot p;
    p.wiperToA = dk.addResistor(wiper, endA, ohms / 2, true);
    return p;
}

// A dual pot wired as two rheostats, each track's wiper tied to its end B: two variable
// resistors of (1 - t) * ohms, from end A to the wiper (the Uni-Vibe's SPEED).
inline Pot addDualRheostat(DKCircuit& dk, int endA, int wiper, int endA2, int wiper2, double ohms) {
    Pot p;
    p.wiperToA = dk.addResistor(wiper, endA, ohms / 2, true);
    p.gangToA = dk.addResistor(wiper2, endA2, ohms / 2, true);
    return p;
}

// Only the wiper-to-end-B half: a variable resistor of t * ohms (an LDR, for example).
inline Pot addRheostat(DKCircuit& dk, int wiper, int endB, double ohms) {
    Pot p;
    p.wiperToB = dk.addResistor(wiper, endB, ohms / 2, true);
    return p;
}

// A trimmer: a pot set once, as the circuit is built, `toB` ohms from the wiper to end B and the
// rest of the track to end A (+1 ohm each, as setPot).
inline void addTrimmer(DKCircuit& dk, int endA, int wiper, int endB, double ohms, double toB) {
    dk.addResistor(endA, wiper, ohms - toB + 1.0);
    dk.addResistor(wiper, endB, toB + 1.0);
}

// Moves a pot to position t; the matrices follow at the next DKCircuit::updateMatrices().
// +1 ohm keeps both halves non-zero at the end stops (as in the SPICE references).
inline void setPot(DKCircuit& dk, const Pot& p, double ohms, double t) {
    const double toB = ohms * std::clamp(t, 0.0, 1.0);
    if (p.wiperToA >= 0) dk.setResistor(p.wiperToA, ohms - toB + 1.0);
    if (p.wiperToB >= 0) dk.setResistor(p.wiperToB, toB + 1.0);
    if (p.gangToA >= 0) dk.setResistor(p.gangToA, ohms - toB + 1.0);
}

// Knob rotation r (0..1) to pot position: (base^r - 1) / (base - 1), linear for base 1.
// An audio ("A", log) pot is base 81: 10 % of the track at mid rotation. A reverse audio
// ("C") pot is base 1/81, the audio taper turned the other way: 90 % at mid rotation.
inline constexpr double kLinear = 1.0, kAudio = 81.0, kReverseAudio = 1.0 / 81.0;
inline double taper(double r, double base) {
    r = std::clamp(r, 0.0, 1.0);
    return std::abs(base - 1.0) < 1e-9 ? r : (std::pow(base, r) - 1.0) / (base - 1.0);
}

}  // namespace pedal
