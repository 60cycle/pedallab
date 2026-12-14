// Fuzz Face, germanium (1966-69): two PNP transistors (NKT275) on a positive-ground 9 V
// battery. The silicon version's circuit with everything reversed and 470 ohm at the top of
// Q2's collector load.
//
// SPICE reference: reference/spice/fuzzface_ge.lib (same designators). The NKT275 card is
// derived for a pair selected the way R.G. Keen describes (Transistors.h).
#include "Models.h"
#include "Transistors.h"

namespace fuzz::models {

namespace {

// The NKT275 at a part's gain, leakage (Icbo, uA) and fT (MHz).
NpnParams nkt275(double gain, double icboMicro, double ftMega) {
    return withFt(withLeakage(withGain(pnp::NKT275, gain), icboMicro * 1e-6), ftMega * 1e6);
}

FuzzCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    const int b1 = dk.addNode(), c1 = dk.addNode(), c2 = dk.addNode(), e2 = dk.addNode();
    const int n3 = dk.addNode(), fw = dk.addNode(), vt = dk.addNode(), out = dk.addNode();

    dk.addCapacitor(in, b1, 2.2e-6);   // C1  input coupling
    dk.addPnp(c1, b1, gnd, nkt275(parts[0], parts[2], parts[4]));  // Q1
    dk.addResistor(vcc, c1, 33e3);     // R1  Q1 collector load
    dk.addPnp(c2, c1, e2, nkt275(parts[1], parts[3], parts[4]));  // Q2, base straight to Q1's collector
    dk.addResistor(vcc, n3, parts[5]); // R2  top of Q2's collector load
    dk.addResistor(n3, c2, 8.2e3);     // R3
    dk.addResistor(e2, b1, 100e3);     // R4  DC feedback, Q2 emitter to Q1 base
    const Pot fuzz = addPot(dk, e2, fw, gnd, 1e3);  // Fuzz, 1k linear
    dk.addCapacitor(fw, gnd, 20e-6);   // C2  bypasses the Fuzz pot's wiper
    dk.addCapacitor(n3, vt, 10e-9);    // C3  output coupling, from the R2-R3 junction
    const Pot volume = addPot(dk, vt, out, gnd, 500e3);  // Volume, 500k audio
    return {.out = out, .knobs = {volume, fuzz}, .probes = {{{"Q1 C", c1}, {"Q2 C", c2}}}};
}

}  // namespace

const FuzzModel fuzzfaceGe{
    .id = "fuzzface_ge",
    .name = "Ge Face",
    .vcc = -9.0,
    .knobs = {{{.name = "Volume", .ohms = 500e3, .taper = kAudio, .rotation = 0.7},
               {.name = "Fuzz", .ohms = 1e3, .taper = kLinear, .rotation = 1.0}}},
    // 3 dB louder than the Si Face at their starting rotations (single coil, 220 Hz)
    .levelTrimDb = -3.0,
    .build = build,
    .parts = {{{.name = "Q1 gain (Bf)", .value = pnp::NKT275.Bf, .min = 20.0, .max = 400.0},
               {.name = "Q2 gain (Bf)", .value = pnp::NKT275.Bf, .min = 20.0, .max = 400.0},
               {.name = "Q1 leakage Icbo", .value = icbo(pnp::NKT275) * 1e6, .min = 0.1, .max = 30.0, .unit = "uA"},
               {.name = "Q2 leakage Icbo", .value = icbo(pnp::NKT275) * 1e6, .min = 0.1, .max = 30.0, .unit = "uA"},
               {.name = "fT (both)", .value = 0.75, .min = 0.1, .max = 20.0, .unit = "MHz"},
               {.name = "R2 top of Q2 load", .value = 470.0, .min = 100.0, .max = 2.2e3, .unit = "ohm"}}},
};

}  // namespace fuzz::models
