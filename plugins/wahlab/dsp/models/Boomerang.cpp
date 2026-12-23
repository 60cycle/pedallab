// Maestro Boomerang, as drawn in guitarix (MaestroBoomerang.sch): a 25k pot between
// 1.5k padding resistors, T2 biased from the supply, 47k across the inductor and no
// resistor from the tank's foot to ground. The inductor's losses are estimated (see boomerang.lib).
//
// SPICE reference: reference/spice/boomerang.lib (same designators).
#include "Models.h"
#include "Transistors.h"

namespace wah::models {

namespace {

// Part values the Guts panel may change (WahModel::parts), in this order.
enum { kRL, kR2 };

CoreCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    const int n1 = dk.addNode(), b1 = dk.addNode(), c1 = dk.addNode(), e1 = dk.addNode();
    const int na = dk.addNode(), nl = dk.addNode(), nb = dk.addNode(), out = dk.addNode();
    const int pa = dk.addNode(), wiper = dk.addNode(), pb = dk.addNode();
    const int b2 = dk.addNode(), e2 = dk.addNode();

    dk.addCapacitor(in, n1, 47e-9);     // C1  input coupling
    dk.addResistor(n1, b1, 48e3);       // R1  input resistor
    dk.addNpn(c1, b1, e1, npn::BC368);  // T1  gain stage
    dk.addResistor(e1, gnd, 120);       // R3
    dk.addResistor(c1, vcc, 10e3);      // R4  collector load
    dk.addResistor(b1, na, parts[kR2]); // R2  base to the tank
    const int tank = dk.addInductor(na, nl, 0.5, true);        // L1
    dk.addResistor(nl, nb, parts[kRL]); // RL  inductor losses (copper and core, estimated)
    dk.addResistor(na, nb, 47e3);       // R6  sets Q (across L1)
    dk.addCapacitor(nb, gnd, 6e-6);     // C2
    dk.addResistor(nb, c1, 1.5e6);      // R5  DC feedback bias
    dk.addCapacitor(c1, out, 0.1e-6);   // C5  output coupling
    dk.addResistor(out, pa, 1.5e3);     // R9
    const Pot pot = addPot(dk, pa, wiper, pb, 25e3);  // P1
    dk.addResistor(pb, gnd, 1.5e3);     // R10
    dk.addCapacitor(wiper, b2, 0.1e-6); // C3
    dk.addResistor(b2, vcc, 620e3);     // R8  T2 bias from the supply
    dk.addNpn(vcc, b2, e2, npn::BC368); // T2  feedback emitter follower
    dk.addResistor(e2, gnd, 8.2e3);     // R7
    dk.addCapacitor(e2, na, 10e-9);     // C4  feedback into the tank
    return {out, pot, tank, na, nb};
}

}  // namespace

const WahModel boomerang{
    .id = "boomerang",
    .name = "Boomer",
    .vcc = 9.0,
    .potOhms = 25e3,
    .qOhms = 47e3,  // the resistor across the tank (Q control)
    // The source gives no taper: the GCB-95's estimates.
    .levelTrimDb = -8.4,
    .taperBase = 81.0,
    .heelRotation = 0.97,
    .toeRotation = 0.03,
    // reference/out/boomerang/metrics.csv, line source.
    .peakHz = {1337, 1337, 1321, 1321, 1306, 1277, 1247, 1191, 1125, 1050, 946, 834, 718, 604, 502, 408},
    .build = build,
    .parts = {{{.key = "l1_loss", .name = "L1 loss", .value = 95.0, .min = 20.0, .max = 400.0, .unit = "ohm"},
               // 4.7k on Maestro's schematic; units with 1.5k, and a claim of 1k, reported
               {.key = "r2_base_tank", .name = "R2 base-tank",
                .value = 4.7e3, .min = 470.0, .max = 22e3, .unit = "ohm"}}},
    // Oscillates with Q up and Range down, from Q = (range + 13) / 8 (wahtool stability: Q +1
    // from -7 semitones, +0.5 from -9, +0.125 from -13). The limit keeps a semitone away.
    .qMax = [](double range) { return std::clamp((range + 12.0) / 8.0, 0.0, 1.0); },
};

}  // namespace wah::models
