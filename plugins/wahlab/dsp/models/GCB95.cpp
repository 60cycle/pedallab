// Dunlop Cry Baby GCB-95, original circuit without the input buffer of later revisions
// (the buffer doesn't change the filter; Source::Line covers a buffered input).
//
// SPICE reference: reference/spice/gcb95.lib (same designators).
#include "Models.h"
#include "Transistors.h"

namespace wah::models {

namespace {

CoreCircuit build(DKCircuit& dk, int in, int vcc, const PartValues&) {
    const int gnd = DKCircuit::ground;
    const int n2 = dk.addNode(), b2 = dk.addNode(), c2 = dk.addNode(), e2 = dk.addNode();
    const int na = dk.addNode(), nb = dk.addNode(), out = dk.addNode(), wiper = dk.addNode();
    const int b3 = dk.addNode(), c3 = dk.addNode(), fb = dk.addNode(), nl = dk.addNode();

    dk.addResistor(in, n2, 68e3);       // R5  input resistor
    dk.addCapacitor(n2, b2, 10e-9);     // C2  input coupling
    dk.addNpn(c2, b2, e2, npn::MPSA18);     // Q2  gain stage
    dk.addResistor(e2, gnd, 390);       // R7
    dk.addResistor(c2, vcc, 22e3);      // R6  collector load
    dk.addResistor(b2, na, 1.5e3);      // R10 base to the tank
    const int tank = dk.addInductor(na, nl, 0.5, true);        // L1  500 mH
    dk.addResistor(nl, nb, 100);        //     L1's losses, copper and core (see gcb95.lib)
    dk.addResistor(na, nb, 33e3);       // R9  sets Q (across L1)
    dk.addCapacitor(nb, gnd, 4.7e-6);   // C11
    dk.addResistor(nb, gnd, 82e3);      // R16
    dk.addResistor(c2, nb, 470e3);      // R8  DC feedback bias
    dk.addCapacitor(c2, out, 0.22e-6);  // C1  output coupling
    const Pot pot = addPot(dk, out, wiper, gnd, 100e3);  // R14 (wiper-output), R12 (wiper-ground)
    dk.addCapacitor(b3, wiper, 0.22e-6);  // C8
    dk.addResistor(b3, c2, 470e3);      // R11 Q3 bias from Q2 collector
    dk.addNpn(c3, b3, fb, npn::MPSA18);     // Q3  feedback emitter follower
    dk.addResistor(c3, vcc, 1e3);       // R18
    dk.addResistor(fb, gnd, 10e3);      // R19
    dk.addCapacitor(fb, na, 10e-9);     // C7  feedback into the tank
    return {out, pot, tank, na, nb};
}

}  // namespace

const WahModel gcb95{
    .id = "gcb95",
    .name = "Classic 95",
    .vcc = 9.0,
    .potOhms = 100e3,
    .qOhms = 33e3,  // the resistor across the tank (Q control)
    // Fitted to CCRMA's measurement of a real GCB-95 (reference/fit_gcb95.py): its peaks at
    // heel, middle and toe (470, 860 and 2275 Hz) put the pot at t = 0.72, 0.17 and as low as
    // it goes. An audio taper with 20% at mid rotation ((b^0.5 - 1) / (b - 1) = 0.2) and a rack
    // that turns the pot through 1%..89% of its travel meets all three. The toe end is the
    // least certain: the measured toe peak is above what the circuit reaches.
    // Heel down = most resistance from wiper to ground.
    .taperBase = 16.0,
    .heelRotation = 0.89,
    .toeRotation = 0.01,
    // reference/out/gcb95/metrics.csv, line source.
    .peakHz = {2193, 2168, 2143, 2094, 2023, 1910, 1783, 1626, 1432, 1247, 1050, 883, 735, 604, 497, 408},
    .build = build,
};

}  // namespace wah::models
