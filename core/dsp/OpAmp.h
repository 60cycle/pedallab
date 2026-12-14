// Op-amps in a DKCircuit netlist: the macro models the SPICE references use (tl07x and
// tl07xbuf in plugins/wahlab/reference/spice/badhorsie2.lib, op741 and op741buf in
// plugins/phaselab/reference/spice/phase90.lib). Two controlled sources around a clamp: no
// slew rate or bandwidth, which the circuits here never reach, and the output swing as two
// diodes to fixed voltages (ClampParams), so it clips softly.
#pragma once

#include "DKCircuit.h"

namespace pedal {

// A section with its own feedback network: open-loop gain 10k into the clamp through 10k,
// then a buffer and 50 ohm out. Not more gain: at 10k the diodes already take the clipped
// output's current through 10k, and a stiffer loop only makes the solver work harder.
inline void addOpAmp(DKCircuit& dk, int inp, int inn, int out, const ClampParams& swing) {
    const int gnd = DKCircuit::ground;
    const int a = dk.addNode(), b = dk.addNode(), o = dk.addNode();
    dk.addVcvs(a, gnd, inp, inn, 10e3);  // E1
    dk.addResistor(a, b, 10e3);          // R1
    dk.addClamp(b, swing);               // Dhi, Dlo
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
