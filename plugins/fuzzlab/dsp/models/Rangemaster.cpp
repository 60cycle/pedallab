// Rangemaster treble booster (1966): one germanium PNP (OC44) on a positive-ground 9 V
// battery. The Boost pot is the collector load, the output its wiper; the small input cap
// makes it a treble booster. The editor tapes over FUZZ on this one-knob model.
//
// SPICE reference: reference/spice/rangemaster.lib (same designators), after R.G. Keen's trace
// of two original units. The OC44 is a measured card (Transistors.h).
#include "Models.h"

namespace fuzz::models {

namespace {

// Part values the Guts panel may change (FuzzModel::parts), in this order.
enum { kGain, kIcbo, kFt, kR2, kR3 };

FuzzCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    const int b1 = dk.addNode(), c1 = dk.addNode(), e1 = dk.addNode(), bw = dk.addNode();
    const int out = dk.addNode();

    dk.addCapacitor(in, b1, 5e-9);      // C1  input coupling
    dk.addResistor(vcc, b1, 470e3);     // R1  base bias to the rail
    dk.addResistor(b1, gnd, parts[kR2]);  // R2  base bias to ground (select on test)
    dk.addPnp(c1, b1, e1, germanium(pnp::OC44, parts[kGain], parts[kIcbo], parts[kFt]));  // Q1
    dk.addResistor(e1, gnd, parts[kR3]);  // R3  emitter (select on test)
    dk.addCapacitor(e1, gnd, 47e-6);    // C3  emitter bypass
    const Pot boost = addPot(dk, c1, bw, vcc, 10e3);  // VR1 Boost: the collector load
    dk.addCapacitor(bw, out, 10e-9);    // C2  output coupling, from the wiper
    return {.out = out, .knobs = {boost}, .probes = {{{"Q1 C", c1}, {"Q1 E", e1}}}};
}

}  // namespace

const FuzzModel rangemaster{
    .id = "rangemaster",
    .name = "Range 66",
    .vcc = -9.0,
    .knobs = {{{.name = "Boost", .ohms = 10e3, .taper = kAudio, .rotation = 1.0}}},
    // A clean booster: its level follows the input's. As loud as the Si Face in the middle of
    // the playing range (single coil, 220 Hz, 0.05..0.2 V), so 6 dB quieter on soft notes and
    // 6 dB louder on hard ones.
    .levelTrimDb = -24.0,
    .build = build,
    .parts = {{{.key = "gain_bf", .name = "Gain (Bf)", .value = pnp::OC44.Bf, .min = 30.0, .max = 600.0},
               {.key = "leakage_icbo", .name = "Leakage Icbo",
                .value = icbo(pnp::OC44) * 1e6, .min = 0.08, .max = 30.0, .unit = "uA"},
               {.key = "ft", .name = "fT", .value = 15.0, .min = 0.1, .max = 50.0, .unit = "MHz"},
               {.key = "r2_base_to_ground", .name = "R2 base to ground",
                .value = 68e3, .min = 10e3, .max = 220e3, .unit = "ohm"},
               {.key = "r3_emitter", .name = "R3 emitter", .value = 3.9e3, .min = 1e3, .max = 10e3, .unit = "ohm"}}},
};

}  // namespace fuzz::models
