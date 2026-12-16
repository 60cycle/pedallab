// Big Muff Pi V3 (c. 1977-78): four NPN stages on +9 V. An input booster, two clipping stages
// with antiparallel diodes from collector to base, the passive tone stack, an output recovery
// stage.
//
// SPICE reference: reference/spice/bigmuff.lib (same designators): ElectroSmash's values,
// checked against Kit Rae's trace of the most common V3. The BC239s are National's 2N5088 card,
// a listed equivalent.
#include "Models.h"

namespace fuzz::models {

namespace {

// Part values the Guts panel may change (FuzzModel::parts), in this order.
enum { kGain, kCollectorLoads, kDiodeKnee };

FuzzCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const NpnParams q = withGain(npn::N2N5088, parts[kGain]);
    const DiodeParams d1n914 = withKnee(diode::D1N914, parts[kDiodeKnee]);
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };

    // Q4: input booster
    const int i1 = node(), b4 = node(), c4 = node(), e4 = node();
    dk.addResistor(in, i1, 39e3);       // R2  input series resistor
    dk.addCapacitor(i1, b4, 1e-6);      // C1  input coupling
    dk.addResistor(b4, gnd, 47e3);      // R14
    dk.addResistor(c4, b4, 470e3);      // R9  collector-base feedback
    dk.addCapacitor(c4, b4, 470e-12);   // C10
    dk.addResistor(vcc, c4, parts[kCollectorLoads]);  // R13 collector load
    dk.addNpn(c4, b4, e4, q);           // Q4
    dk.addResistor(e4, gnd, 100);       // R22

    // Sustain, 100k linear: lug 3 at C4, lug 1 at R23
    const int s3 = node(), sw = node(), s1 = node();
    dk.addCapacitor(c4, s3, 1e-6);      // C4
    const Pot sustain = addPot(dk, s3, sw, s1, 100e3);  // R24
    dk.addResistor(s1, gnd, 1e3);       // R23 sustain floor

    // Q3 and Q2: the clipping stages, the diodes across collector and base through a 1u cap
    auto clipper = [&](int from, double cIn, int& c) {
        const int i = node(), b = node(), d = node(), e = node();
        c = node();
        dk.addCapacitor(from, i, cIn);                     // C5 / C13
        dk.addResistor(i, b, 10e3);                        // R19 / R12
        dk.addResistor(b, gnd, 100e3);                     // R20 / R16
        dk.addResistor(c, b, 470e3);                       // R17 / R15
        dk.addCapacitor(c, b, 470e-12);                    // C12 / C11
        dk.addCapacitor(b, d, 1e-6);                       // C6 / C7
        dk.addDiodePair(d, c, d1n914);                     // D3+D4 / D1+D2
        dk.addResistor(vcc, c, parts[kCollectorLoads]);  // R18 / R11 collector load
        dk.addNpn(c, b, e, q);                             // Q3 / Q2
        dk.addResistor(e, gnd, 150);                       // R21 / R10
    };
    int c3 = 0, c2 = 0;
    clipper(sw, 100e-9, c3);
    clipper(c3, 100e-9, c2);

    // Tone stack: low-pass R8/C8 to TL, high-pass C9/R5 to TH; the pot blends them
    const int tl = node(), th = node(), tw = node();
    dk.addResistor(c2, tl, 39e3);       // R8
    dk.addCapacitor(tl, gnd, 10e-9);    // C8
    dk.addCapacitor(c2, th, 4e-9);      // C9
    dk.addResistor(th, gnd, 22e3);      // R5
    const Pot tone = addPot(dk, th, tw, tl, 100e3);  // R25: lug 3 treble, lug 1 bass

    // Q1: output recovery stage
    const int b1 = node(), c1 = node(), e1 = node(), v3 = node(), out = node();
    dk.addCapacitor(tw, b1, 100e-9);    // C3
    dk.addResistor(vcc, b1, 430e3);     // R7  bias divider
    dk.addResistor(b1, gnd, 100e3);     // R3
    dk.addResistor(vcc, c1, 15e3);      // R6  collector load
    dk.addNpn(c1, b1, e1, q);           // Q1
    dk.addResistor(e1, gnd, 3.3e3);     // R4  emitter, unbypassed
    dk.addCapacitor(c1, v3, 100e-9);    // C2  output coupling
    const Pot volume = addPot(dk, v3, out, gnd, 100e3);  // R26, the wiper is the output
    return {.out = out, .knobs = {volume, sustain, tone}, .probes = {{{"Q4 C", c4}, {"Q3 C", c3}, {"Q2 C", c2}, {"Q1 C", c1}}}};
}

}  // namespace

const FuzzModel bigMuff{
    .id = "bigmuff",
    .name = "Muff 77",
    .vcc = 9.0,
    .knobs = {{{.name = "Volume", .ohms = 100e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Sustain", .ohms = 100e3, .taper = kLinear, .rotation = 0.6},
               {.name = "Tone", .ohms = 100e3, .taper = kLinear, .rotation = 0.5}}},
    // 16 dB louder than the Si Face at their starting rotations (single coil, 220 Hz)
    .levelTrimDb = -16.0,
    .build = build,
    .parts = {{{.key = "gain_bf_all_four", .name = "Gain (Bf, all four)",
                .value = npn::N2N5088.Bf, .min = 100.0, .max = 3000.0},
               {.key = "r13_r18_r11_collector_loads", .name = "R13 R18 R11 collector loads",
                .value = 10e3, .min = 4.7e3, .max = 22e3, .unit = "ohm"},
               {.key = "diode_knee_n", .name = "Diode knee N", .value = diode::D1N914.N, .min = 1.0, .max = 2.5}}},
};

}  // namespace fuzz::models
