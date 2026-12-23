// Op-amps in a DKCircuit netlist: the macro models the SPICE references use (opamp and
// opampbuf in core/spice/opamps.lib). Two controlled sources around a clamp: no slew rate or
// bandwidth, which the circuits here never reach, and the output swing as two diodes to
// fixed voltages (ClampParams), so it clips softly.
#pragma once

#include <numbers>

#include "DKCircuit.h"

namespace pedal {

// The output swing of the pedals' op-amps (LM741, TL07x, LF4xx) on a single supply of `vcc`: the
// clamp's diodes go to 2 V from either rail, so the output reaches about 1.3 .. 1.4 V from them.
constexpr ClampParams opAmpSwing(double vcc) { return {.vHigh = vcc - 2.0, .vLow = 2.0}; }

// A section with its own feedback network: open-loop gain 10k into the clamp through 10k,
// then a buffer and 50 ohm out. Not more gain: at 10k the diodes already take the clipped
// output's current through 10k, and a stiffer loop only makes the solver work harder.
//
// gbw > 0 (Hz): the gain falls from 10k at a pole, a capacitor at the clamp (opampbw in
// opamps.lib). For a comparator, an op-amp with positive feedback: without it the output has
// no state, and about the flip three outputs solve the circuit (both rails and the unstable
// middle), where the solver may stop on the wrong one. With the pole the flip is a few samples'
// swing, one solution each, if the capacitor's conductance in a sample (2 C fs) outweighs the
// loop's: 10k times the feedback fraction over 10k.
inline void addOpAmp(DKCircuit& dk, int inp, int inn, int out, const ClampParams& swing, double gbw = 0.0) {
    const int gnd = DKCircuit::ground;
    const int a = dk.addNode(), b = dk.addNode(), o = dk.addNode();
    dk.addVcvs(a, gnd, inp, inn, 10e3);  // E1
    dk.addResistor(a, b, 10e3);          // R1
    dk.addClamp(b, swing);               // Dhi, Dlo
    if (gbw > 0.0) dk.addCapacitor(b, gnd, 1.0 / (2.0 * std::numbers::pi * gbw));  // Cb
    dk.addVcvs(o, gnd, b, gnd, 1.0);     // E2
    dk.addResistor(o, out, 50);          // Rout
}

// A unity-gain follower: the input copied to the clamp through 1k.
inline void addFollower(DKCircuit& dk, int inp, int out, const ClampParams& swing) {
    const int gnd = DKCircuit::ground;
    const int a = dk.addNode(), b = dk.addNode(), o = dk.addNode();
    dk.addVcvs(a, gnd, inp, gnd, 1.0);  // E1
    dk.addResistor(a, b, 1e3);          // R1
    dk.addClamp(b, swing);              // Dhi, Dlo
    dk.addVcvs(o, gnd, b, gnd, 1.0);    // E2
    dk.addResistor(o, out, 50);         // Rout
}

}  // namespace pedal
