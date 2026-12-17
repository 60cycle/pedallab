// Fuzz Face: two transistors in a feedback pair, built silicon (two NPNs, BC108C, BC109C and
// the like, on +9 V) and germanium (1966-69: two NKT275 PNPs on a positive-ground 9 V
// battery). The germanium one is the silicon circuit with everything reversed and 470 ohm at the
// top of Q2's collector load.
//
// SPICE references: reference/spice/fuzzface_si.lib, after Fuzz Central's schematic of the
// silicon Fuzz Face, and reference/spice/fuzzface_ge.lib (both with the same designators). The
// NKT275 card is derived for a pair selected the way R.G. Keen describes (Transistors.h).
#include "Models.h"

namespace fuzz::models {

namespace {

// The circuit both are built on: Q1 and Q2 NPNs on a positive supply, or PNPs on a negative
// one; R2, the top of Q2's collector load, its ohms.
FuzzCircuit fuzzFace(DKCircuit& dk, int in, int vcc, bool pnp, const NpnParams& q1, const NpnParams& q2, double r2) {
    const int gnd = DKCircuit::ground;
    const int b1 = dk.addNode(), c1 = dk.addNode(), c2 = dk.addNode(), e2 = dk.addNode();
    const int n3 = dk.addNode(), fw = dk.addNode(), vt = dk.addNode(), out = dk.addNode();
    const auto addQ = [&dk, pnp](int c, int b, int e, const NpnParams& q) {
        if (pnp) dk.addPnp(c, b, e, q);
        else dk.addNpn(c, b, e, q);
    };

    dk.addCapacitor(in, b1, 2.2e-6);   // C1  input coupling
    addQ(c1, b1, gnd, q1);             // Q1
    dk.addResistor(vcc, c1, 33e3);     // R1  Q1 collector load
    addQ(c2, c1, e2, q2);              // Q2, base straight to Q1's collector
    dk.addResistor(vcc, n3, r2);       // R2  top of Q2's collector load
    dk.addResistor(n3, c2, 8.2e3);     // R3
    dk.addResistor(e2, b1, 100e3);     // R4  DC feedback, Q2 emitter to Q1 base
    const Pot fuzz = addPot(dk, e2, fw, gnd, 1e3);  // Fuzz, 1k linear
    dk.addCapacitor(fw, gnd, 20e-6);   // C2  bypasses the Fuzz pot's wiper
    dk.addCapacitor(n3, vt, 10e-9);    // C3  output coupling, from the R2-R3 junction
    const Pot volume = addPot(dk, vt, out, gnd, 500e3);  // Volume, 500k audio
    return {.out = out, .knobs = {volume, fuzz}, .probes = {{{"Q1 C", c1}, {"Q2 C", c2}}}};
}

// Part values the Guts panel may change (FuzzModel::parts), in this order: the silicon one's, the
// germanium one's.
namespace si { enum { kQ1Gain, kQ2Gain, kR2 }; }
namespace ge { enum { kQ1Gain, kQ2Gain, kQ1Icbo, kQ2Icbo, kFt, kR2 }; }

FuzzCircuit buildSi(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    using namespace si;
    return fuzzFace(dk, in, vcc, false, withGain(npn::BC109C, parts[kQ1Gain]), withGain(npn::BC109C, parts[kQ2Gain]),
                    parts[kR2]);
}

FuzzCircuit buildGe(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    using namespace ge;
    return fuzzFace(dk, in, vcc, true, germanium(pnp::NKT275, parts[kQ1Gain], parts[kQ1Icbo], parts[kFt]),
                    germanium(pnp::NKT275, parts[kQ2Gain], parts[kQ2Icbo], parts[kFt]), parts[kR2]);
}

constexpr std::array<KnobSpec, kMaxKnobs> kKnobs{{{.name = "Volume", .ohms = 500e3, .taper = kAudio, .rotation = 0.7},
                                                  {.name = "Fuzz", .ohms = 1e3, .taper = kLinear, .rotation = 1.0}}};

}  // namespace

const FuzzModel fuzzfaceSi{
    .id = "fuzzface_si",
    .name = "Si Face",
    .vcc = 9.0,
    .knobs = kKnobs,
    .build = buildSi,
    .parts = {{{.key = "q1_gain_bf", .name = "Q1 gain (Bf)", .value = npn::BC109C.Bf, .min = 50.0, .max = 2000.0},
               {.key = "q2_gain_bf", .name = "Q2 gain (Bf)", .value = npn::BC109C.Bf, .min = 50.0, .max = 2000.0},
               {.key = "r2_top_of_q2_load", .name = "R2 top of Q2 load",
                .value = 330.0, .min = 100.0, .max = 2.2e3, .unit = "ohm"}}},
};

const FuzzModel fuzzfaceGe{
    .id = "fuzzface_ge",
    .name = "Ge Face",
    .vcc = -9.0,
    .knobs = kKnobs,
    // 1.9 dB louder than the Si Face at their starting rotations (fuzztool loudness)
    .levelTrimDb = -1.9,
    .build = buildGe,
    .parts = {{{.key = "q1_gain_bf", .name = "Q1 gain (Bf)", .value = pnp::NKT275.Bf, .min = 20.0, .max = 400.0},
               {.key = "q2_gain_bf", .name = "Q2 gain (Bf)", .value = pnp::NKT275.Bf, .min = 20.0, .max = 400.0},
               {.key = "q1_leakage_icbo", .name = "Q1 leakage Icbo",
                .value = icbo(pnp::NKT275) * 1e6, .min = 0.1, .max = 30.0, .unit = "uA"},
               {.key = "q2_leakage_icbo", .name = "Q2 leakage Icbo",
                .value = icbo(pnp::NKT275) * 1e6, .min = 0.1, .max = 30.0, .unit = "uA"},
               {.key = "ft_both", .name = "fT (both)", .value = 0.75, .min = 0.1, .max = 20.0, .unit = "MHz"},
               {.key = "r2_top_of_q2_load", .name = "R2 top of Q2 load",
                .value = 470.0, .min = 100.0, .max = 2.2e3, .unit = "ohm"}}},
};

}  // namespace fuzz::models
