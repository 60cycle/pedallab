// Tone Bender MkII (1966): a booster (Q1) into a Fuzz Face pair (Q2, Q3), three germanium
// PNPs (OC75) on a positive-ground 9 V battery. Q1 has no bias from the rail: its own leakage
// sets its current. The output comes from between Q3's two collector resistors.
//
// SPICE reference: reference/spice/tonebender_mk2.lib (same designators), the 1966 OC75
// large board.
#include "Models.h"

namespace fuzz::models {

namespace {

// Part values the Guts panel may change (FuzzModel::parts), in this order.
enum { kQ1Gain, kQ2Gain, kQ3Gain, kQ1Icbo, kQ23Icbo, kFt };

FuzzCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    const int b1 = dk.addNode(), c1 = dk.addNode(), b2 = dk.addNode(), c2 = dk.addNode();
    const int c3 = dk.addNode(), e3 = dk.addNode(), aw = dk.addNode(), ox = dk.addNode();
    const int lv = dk.addNode(), out = dk.addNode();

    dk.addCapacitor(in, gnd, 10e-9);    // C1  input to ground
    dk.addCapacitor(in, b1, 5e-6);      // C2  input coupling
    dk.addResistor(b1, gnd, 10e3);      // R1  Q1 base to ground, its only bias
    dk.addPnp(c1, b1, gnd, germanium(pnp::OC75, parts[kQ1Gain], parts[kQ1Icbo], parts[kFt]));  // Q1  booster
    dk.addResistor(vcc, c1, 10e3);      // R2  Q1 collector load
    dk.addCapacitor(c1, b2, 0.1e-6);    // C3  Q1 to Q2 coupling
    dk.addPnp(c2, b2, gnd, germanium(pnp::OC75, parts[kQ2Gain], parts[kQ23Icbo], parts[kFt]));  // Q2
    dk.addResistor(vcc, c2, 47e3);      // R3  Q2 collector load
    dk.addPnp(c3, c2, e3, germanium(pnp::OC75, parts[kQ3Gain], parts[kQ23Icbo], parts[kFt]));  // Q3, base straight from Q2's collector
    dk.addResistor(e3, b2, 100e3);      // R6  feedback, Q3 emitter to Q2 base
    const Pot attack = addPot(dk, e3, aw, gnd, 1e3);  // VR1 Attack, 1k linear
    dk.addCapacitor(aw, gnd, 5e-6);     // C4  Attack bypass
    dk.addResistor(c3, ox, 8.2e3);      // R5  Q3 collector load
    dk.addResistor(ox, vcc, 470);       // R4  rail end; the output is taken here
    dk.addCapacitor(ox, lv, 10e-9);     // C5  output coupling
    const Pot level = addPot(dk, lv, out, gnd, 100e3);  // VR2 Level, the wiper is the output
    return {.out = out, .knobs = {level, attack}, .probes = {{{"Q1 C", c1}, {"Q2 C", c2}, {"Q3 C", c3}}}};
}

}  // namespace

const FuzzModel toneBenderMk2{
    .id = "tonebender_mk2",
    .name = "Bender II",
    .vcc = -9.0,
    .knobs = {{{.name = "Level", .ohms = 100e3, .taper = kAudio, .rotation = 0.7},
               {.name = "Attack", .ohms = 1e3, .taper = kLinear, .rotation = 1.0}}},
    // 2.5 dB louder than the Si Face at their starting rotations (single coil, 220 Hz)
    .levelTrimDb = -2.5,
    .build = build,
    // Leakage can't go below the 4.4 uA the OC75 card's Is and Br give (withLeakage).
    .parts = {{{.key = "q1_gain_bf", .name = "Q1 gain (Bf)", .value = pnp::OC75.Bf, .min = 20.0, .max = 400.0},
               {.key = "q2_gain_bf", .name = "Q2 gain (Bf)", .value = pnp::OC75.Bf, .min = 20.0, .max = 400.0},
               {.key = "q3_gain_bf", .name = "Q3 gain (Bf)", .value = pnp::OC75.Bf, .min = 20.0, .max = 400.0},
               {.key = "q1_leakage_icbo", .name = "Q1 leakage Icbo",
                .value = icbo(pnp::OC75) * 1e6, .min = 4.3, .max = 60.0, .unit = "uA"},
               {.key = "q2_q3_leakage_icbo", .name = "Q2, Q3 leakage Icbo",
                .value = icbo(pnp::OC75) * 1e6, .min = 4.3, .max = 60.0, .unit = "uA"},
               {.key = "ft_all", .name = "fT (all)", .value = 0.9, .min = 0.1, .max = 20.0, .unit = "MHz"}}},
};

}  // namespace fuzz::models
