// Colorsound wah, as drawn in guitarix (ColorsoundWah.sch), without R10 and with the inductor's
// losses (see reference/spice/colorsound.lib for why).
//
// Unlike the Cry Baby family: T1's emitter is grounded, there is no Q resistor across
// the inductor, T2's collector goes straight to the supply, and the output comes from
// a 100k/100k divider on the pot.
//
// SPICE reference: reference/spice/colorsound.lib (same designators).
#include "Models.h"
#include "Transistors.h"

namespace wah::models {

namespace {

CoreCircuit build(DKCircuit& dk, int in, int vcc, const PartValues&) {
    const int gnd = DKCircuit::ground;
    const int n1 = dk.addNode(), b1 = dk.addNode(), c1 = dk.addNode();
    const int na = dk.addNode(), nl = dk.addNode(), nb = dk.addNode();
    const int pa = dk.addNode(), wiper = dk.addNode();
    const int b2 = dk.addNode(), e2 = dk.addNode(), out = dk.addNode();

    dk.addCapacitor(in, n1, 10e-9);     // C1  input coupling
    dk.addResistor(n1, b1, 100e3);      // R1  input resistor
    dk.addNpn(c1, b1, gnd, npn::BC109C);  // T1  gain stage
    dk.addResistor(c1, vcc, 22e3);      // R2  collector load
    dk.addResistor(b1, na, 1.5e3);      // R3  base to the tank
    dk.addResistor(na, nl, 70);         // RL  inductor losses (copper and core)
    const int tank = dk.addInductor(nl, nb, 0.5, true);        // L1
    dk.addCapacitor(nb, gnd, 10e-6);    // C2
    dk.addResistor(nb, gnd, 100e3);     // R5
    dk.addResistor(nb, c1, 470e3);      // R4  DC feedback bias
    dk.addCapacitor(c1, pa, 0.22e-6);   // C4  output coupling
    const Pot pot = addPot(dk, pa, wiper, gnd, 99e3);  // P1
    dk.addCapacitor(wiper, b2, 0.22e-6);  // C3
    dk.addResistor(b2, c1, 470e3);      // R6  T2 bias from T1 collector
    dk.addNpn(vcc, b2, e2, npn::BC109C);  // T2  feedback emitter follower
    dk.addResistor(e2, gnd, 10e3);      // R7
    dk.addCapacitor(e2, na, 10e-9);     // C7  feedback into the tank
    dk.addResistor(pa, out, 100e3);     // R8  output divider
    dk.addResistor(out, gnd, 100e3);    // R9
    return {out, pot, tank, na, nb};
}

}  // namespace

const WahModel colorsound{
    .id = "colorsound",
    .name = "Color 70",
    .vcc = 9.0,
    .potOhms = 99e3,
    // Taper: guitarix's a=5. Travel: puts the peaks where a real Sola Sound wah has them,
    // 324 Hz at the heel and as high as the circuit goes at the toe (2.09 kHz, set by L1 and
    // C7; two real units measure 1.96 and 2.22 kHz), reference/measured.py.
    .levelTrimDb = -3.8,
    .taperBase = 148.413,
    .heelRotation = 0.787,
    .toeRotation = 0.028,
    // reference/out/colorsound/metrics.csv, line source.
    .peakHz = {2094, 2000, 1888, 1762, 1589, 1400, 1191, 1002, 834, 686, 557, 453, 368, 303, 249, 205},
    .build = build,
    // Stable at every Q and Range (wahtool stability). Before R10 was removed it oscillated
    // from Range -8 and stopped at -6.
};

}  // namespace wah::models
