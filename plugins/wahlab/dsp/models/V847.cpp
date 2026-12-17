// Vox V847, as drawn in guitarix (VoxWahV847.sch), with a plain 100k pot and the inductor's
// losses (see reference/spice/v847.lib for why).
//
// SPICE reference: reference/spice/v847.lib (same designators).
//
// The GCB-95's circuit but for R4 (510 ohms, the GCB-95's R7 390) and R5 (100k, its R16 82k),
// kept a netlist of its own so that it reads like its schematic.
#include "Models.h"
#include "Transistors.h"

namespace wah::models {

namespace {

CoreCircuit build(DKCircuit& dk, int in, int vcc, const PartValues&) {
    const int gnd = DKCircuit::ground;
    const int n1 = dk.addNode(), b1 = dk.addNode(), c1 = dk.addNode(), e1 = dk.addNode();
    const int na = dk.addNode(), nl = dk.addNode(), nb = dk.addNode(), out = dk.addNode();
    const int wiper = dk.addNode();
    const int b2 = dk.addNode(), c2 = dk.addNode(), e2 = dk.addNode();

    dk.addResistor(in, n1, 68e3);       // R1  input resistor
    dk.addCapacitor(n1, b1, 10e-9);     // C1  input coupling
    dk.addNpn(c1, b1, e1, npn::MPSA18); // T1  gain stage
    dk.addResistor(e1, gnd, 510);       // R4
    dk.addResistor(c1, vcc, 22e3);      // R3  collector load
    dk.addResistor(b1, na, 1.5e3);      // R2  base to the tank
    const int tank = dk.addInductor(na, nl, 0.5, true);        // L1
    dk.addResistor(nl, nb, 100);        // RL  inductor losses (copper and core)
    dk.addResistor(na, nb, 33e3);       // R7  sets Q (across L1)
    dk.addCapacitor(nb, gnd, 4.7e-6);   // C2
    dk.addResistor(nb, gnd, 100e3);     // R5
    dk.addResistor(nb, c1, 470e3);      // R6  DC feedback bias
    dk.addCapacitor(c1, out, 0.22e-6);  // C6  output coupling
    const Pot pot = addPot(dk, out, wiper, gnd, 100e3);  // P1
    dk.addCapacitor(wiper, b2, 0.22e-6);  // C4
    dk.addResistor(b2, c1, 470e3);      // R8  T2 bias from T1 collector
    dk.addNpn(c2, b2, e2, npn::MPSA18); // T2  feedback emitter follower
    dk.addResistor(c2, vcc, 1e3);       // R9
    dk.addResistor(e2, gnd, 10e3);      // R10
    dk.addCapacitor(e2, na, 10e-9);     // C3  feedback into the tank
    return {out, pot, tank, na, nb};
}

}  // namespace

const WahModel v847{
    .id = "v847",
    .name = "Brit 67",
    .vcc = 9.0,
    .potOhms = 100e3,
    .qOhms = 33e3,  // the resistor across the tank (Q control)
    // The GCB-95's fitted taper (20 % at mid rotation), and the travel that puts the peaks where
    // a real V847 has them: 488 Hz at the heel, 2196 Hz at the toe (reference/measured.py).
    .levelTrimDb = +1.3,
    .taperBase = 16.0,
    .heelRotation = 0.928,
    .toeRotation = 0.005,
    // reference/out/v847/metrics.csv, line source.
    .peakHz = {2193, 2193, 2168, 2119, 2047, 1954, 1845, 1683, 1517, 1321, 1125, 957, 796, 655, 545, 443},
    .build = build,
};

}  // namespace wah::models
