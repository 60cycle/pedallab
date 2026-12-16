// Octavia (Tycobrahe, 1973-76: their copy of a 1968-69 Roger Mayer unit): a fuzz stage, then a
// transformer and two germanium diodes as a full-wave rectifier, so the octave up. Positive
// ground, 9 V battery. The input transistor runs inverted, as in the originals.
//
// SPICE reference: reference/spice/octavia.lib (same designators, Jeorge Tripps' trace of
// three originals), which also gives the sources. The transformer is the Xicon 42TM022 the
// reissue and most clones use, at the inductance builders measured (Xicon publishes none).
#include "Models.h"

namespace fuzz::models {

namespace {

// T1, Xicon 42TM022 (XC-600134): turns of the whole 1.5k centre-tapped winding per turn of the
// driven 600 ohm one, and their DC resistances (45 and 65 ohm, split evenly between the halves).
constexpr double kTurns = 1.725, kDrivenOhms = 45.0, kHalfOhms = 32.5;

// Part values the Guts panel may change (FuzzModel::parts), in this order.
enum { kT1Henries, kLeakage, kQ3Br, kQ12Gain, kDiodeIs, kC4 };

FuzzCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    const int b1 = dk.addNode(), bd = dk.addNode(), q3c = dk.addNode(), q3e = dk.addNode();
    const int n6 = dk.addNode(), fb = dk.addNode(), bst = dk.addNode(), e1 = dk.addNode();
    const int e2 = dk.addNode(), c2 = dk.addNode(), t6 = dk.addNode(), tp = dk.addNode();
    const int ta = dk.addNode(), tb = dk.addNode(), t1 = dk.addNode(), t3 = dk.addNode();
    const int vt = dk.addNode(), out = dk.addNode();

    NpnParams q3 = npn::MPSA18;
    q3.Br = parts[kQ3Br];
    const NpnParams q12 = withGain(pnp::MPS6519, parts[kQ12Gain]);
    DiodeParams d = diode::D1N34A;
    d.Is = parts[kDiodeIs] * 1e-6;

    // input and bias
    dk.addCapacitor(in, b1, 0.1e-6);    // C1  input coupling
    dk.addCapacitor(b1, gnd, 150e-12);  // C2
    dk.addResistor(b1, gnd, 680e3);     // R3
    dk.addResistor(b1, bd, 820e3);      // R1
    dk.addResistor(bd, vcc, 180e3);     // R4
    dk.addCapacitor(bd, gnd, 33e-6);    // C7  bias decoupling
    // input stage, inverted: the collector lead to R7, the emitter lead to R5
    dk.addNpn(q3c, b1, q3e, q3);        // Q3  MPSA18
    dk.addResistor(q3e, gnd, 220e3);    // R5
    dk.addResistor(q3e, n6, 220);       // R6
    dk.addCapacitor(n6, gnd, 1e-9);     // C3
    dk.addResistor(q3c, fb, 1e3);       // R7
    dk.addResistor(fb, c2, 47e3);       // R8  feedback from Q2's collector
    dk.addCapacitor(fb, bst, parts[kC4] * 1e-6);  // C4  to the Boost pot
    // Boost, 1k linear: lug 3 at C4, the wiper tied to lug 1 at ground, so only lug 3 to the
    // wiper is in circuit
    const Pot boost{.wiperToA = dk.addResistor(gnd, bst, 500.0, true)};
    // emitter follower and output stage
    dk.addPnp(vcc, q3e, e1, q12);       // Q1  MPS6519, collector on the rail
    dk.addResistor(e1, gnd, 22e3);      // R9
    dk.addPnp(c2, e1, e2, q12);         // Q2  MPS6519
    dk.addResistor(e2, gnd, 470);       // R2
    dk.addCapacitor(e2, gnd, 220e-6);   // C5  emitter bypass
    dk.addResistor(c2, vcc, 1.2e3);     // R10 collector load
    dk.addCapacitor(c2, t6, 33e-6);     // C6  to T1
    // T1: the 600 ohm winding driven, the 1.5k one's halves in antiphase into the diodes
    dk.addResistor(t6, tp, kDrivenOhms);
    dk.addInductor(tp, gnd, parts[kT1Henries]);  // magnetizing inductance, seen from the driven winding
    dk.addTransformer(tp, gnd, ta, gnd, kTurns / 2.0);
    dk.addTransformer(tp, gnd, gnd, tb, kTurns / 2.0);
    dk.addResistor(ta, t1, kHalfOhms);
    dk.addResistor(tb, t3, kHalfOhms);
    dk.addDiode(t1, vt, d);             // D1  germanium
    dk.addDiode(t3, vt, d);             // D2
    dk.addResistor(t1, vt, parts[kLeakage]);  // their reverse leakage
    dk.addResistor(t3, vt, parts[kLeakage]);
    const Pot volume = addPot(dk, vt, out, gnd, 500e3);  // Volume, 500k audio
    return {.out = out,
            .knobs = {volume, boost},
            .probes = {{{"Q3 E", q3e}, {"Q3 C", q3c}, {"Q1 E", e1}, {"Q2 C", c2}}}};
}

}  // namespace

const FuzzModel octavia{
    .id = "octavia",
    .name = "Octavia",
    .vcc = -9.0,
    .knobs = {{{.name = "Volume", .ohms = 500e3, .taper = kAudio, .rotation = 0.7},
               {.name = "Boost", .ohms = 1e3, .taper = kLinear, .rotation = 1.0}}},
    // As loud as the Si Face at the starting knobs (single coil, 220 Hz, 0.05..0.2 V): the
    // transformer's swing makes it 23 dB louder.
    .levelTrimDb = -23.0,
    .build = build,
    .parts = {{{.key = "t1_inductance", .name = "T1 inductance", .value = 0.25, .min = 0.05, .max = 2.0, .unit = "H"},
               {.key = "d1_d2_leakage", .name = "D1 D2 leakage",
                .value = 1.5e6, .min = 0.3e6, .max = 10e6, .unit = "ohm"},
               {.key = "q3_reverse_gain_br", .name = "Q3 reverse gain (Br)",
                .value = npn::MPSA18.Br, .min = 1.0, .max = 30.0},
               {.key = "q1_q2_gain_bf", .name = "Q1, Q2 gain (Bf)",
                .value = pnp::MPS6519.Bf, .min = 30.0, .max = 1000.0},
               {.key = "d1_d2_is", .name = "D1 D2 Is",
                .value = diode::D1N34A.Is * 1e6, .min = 0.05, .max = 5.0, .unit = "uA"},
               {.key = "c4_boost_bypass", .name = "C4 boost bypass",
                .value = 100.0, .min = 10.0, .max = 220.0, .unit = "uF"}}},
};

}  // namespace fuzz::models
