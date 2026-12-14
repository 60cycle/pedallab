// Fuzz Face, silicon: two NPN transistors (BC108C, BC109C and the like) on a +9 V supply.
//
// SPICE reference: reference/spice/fuzzface_si.lib (same designators), after Fuzz Central's
// schematic of the silicon Fuzz Face.
#include "Models.h"
#include "Transistors.h"

namespace fuzz::models {

namespace {

FuzzCircuit build(DKCircuit& dk, int in, int vcc) {
    const int gnd = DKCircuit::ground;
    const int b1 = dk.addNode(), c1 = dk.addNode(), c2 = dk.addNode(), e2 = dk.addNode();
    const int n3 = dk.addNode(), fw = dk.addNode(), vt = dk.addNode(), out = dk.addNode();

    dk.addCapacitor(in, b1, 2.2e-6);   // C1  input coupling
    dk.addNpn(c1, b1, gnd, npn::BC109C);  // Q1
    dk.addResistor(vcc, c1, 33e3);     // R1  Q1 collector load
    dk.addNpn(c2, c1, e2, npn::BC109C);   // Q2, base straight to Q1's collector
    dk.addResistor(vcc, n3, 330);      // R2  top of Q2's collector load
    dk.addResistor(n3, c2, 8.2e3);     // R3
    dk.addResistor(e2, b1, 100e3);     // R4  DC feedback, Q2 emitter to Q1 base
    const Pot fuzz = addPot(dk, e2, fw, gnd, 1e3);  // Fuzz, 1k linear
    dk.addCapacitor(fw, gnd, 20e-6);   // C2  bypasses the Fuzz pot's wiper
    dk.addCapacitor(n3, vt, 10e-9);    // C3  output coupling, from the R2-R3 junction
    const Pot volume = addPot(dk, vt, out, gnd, 500e3);  // Volume, 500k audio
    return {out, {volume, fuzz}};
}

}  // namespace

const FuzzModel fuzzfaceSi{
    .id = "fuzzface_si",
    .name = "Si Face",
    .vcc = 9.0,
    .knobs = {{{.name = "Volume", .ohms = 500e3, .taper = kAudio, .rotation = 0.7},
               {.name = "Fuzz", .ohms = 1e3, .taper = kLinear, .rotation = 1.0}}},
    .build = build,
};

}  // namespace fuzz::models
