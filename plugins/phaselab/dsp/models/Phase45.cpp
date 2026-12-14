// MXR Phase 45: the Phase 90's two-stage sibling (1976). An input stage with a gain of 1.5,
// two JFET all-pass stages on a 4 V bias line, the dry and the shifted signal mixed through
// two resistors, swept by an op-amp relaxation oscillator. Two stages make one notch, where
// the Phase 90's four make two: a gentler sweep. No switch.
//
// Each JFET's gate gets half its drain-source voltage back, through a divider from the drain
// (R12 and R14, R13 and R15) and a capacitor (C5, C6): the square law's bend cancels, so the
// channel is a resistor for the signal however far it swings, and the stage distorts less
// than the Phase 90's. The LFO reaches the gates through R17 and R18.
//
// Circuit and designators: General Guitar Gadgets' trace (schematic "MXR Phase 45", version
// 2012January13). Its op-amps are TL072s. Left out: the supply filter and the bypass
// switching. The bias line (a 4.7 V zener D1 behind R16 10k, bypassed by C7 10u) is an ideal
// source at 4.0 V, what GGG measured on their replica: the zener at its low current.
//
// SPICE reference: reference/spice/phase45.lib (same designators).
#include "Models.h"
#include "OpAmp.h"

namespace phase::models {

namespace {

constexpr double kVcc = 9.0;
// TL072 on 9 V: the output swings to about 1.4 V from either rail (the clamp's diodes add
// their drop to these).
constexpr ClampParams kTL072{.vHigh = kVcc - 2.0, .vLow = 2.0, .Is = 1e-14};

// Part values the Guts panel may change (PhaseModel::parts), in this order.
enum { kTrim, kVp, kIdss, kSpread, kVb };

// The bias line: D1 and R16, an ideal source that follows the supply.
int addBiasLine(DKCircuit& dk, int vcc, const PartValues& parts) {
    const int vb = dk.addNode();
    dk.addVcvs(vb, DKCircuit::ground, vcc, DKCircuit::ground, parts[kVb] / kVcc);  // D1, R16, C7
    return vb;
}

void build(AudioPath& path, int in, const PartValues& parts) {
    DKCircuit& dk = path.dk();
    const int gnd = DKCircuit::ground, vcc = path.vcc();
    auto node = [&dk] { return dk.addNode(); };
    const int vb = addBiasLine(dk, vcc, parts), g = node();

    // IC1a: the input, biased to the line through R3, with a gain of 1 + R4 / R2
    const int n1 = node(), a = node(), inn1 = node(), x1 = node();
    dk.addResistor(in, gnd, 1.5e6);      // R28: no pop when switched in
    dk.addCapacitor(in, n1, 10e-9);      // C1
    dk.addResistor(n1, a, 10e3);         // R1
    dk.addResistor(a, vb, 470e3);        // R3
    dk.addResistor(inn1, vb, 20e3);      // R2
    dk.addResistor(inn1, x1, 10e3);      // R4
    addOpAmp(dk, a, inn1, x1, kTL072);   // IC1a

    // IC1b, IC2a: all-pass stages. The input through R5, R7 to the inverting input, R6, R8
    // back from the output; through C2, C3 to the non-inverting input, which the JFET's
    // channel Q1, Q2 ties to the bias line. The gate: the LFO's line through R17, R18, and
    // half the drain voltage through C5, C6 from the divider R12 + R14, R13 + R15. A matched
    // pair, spread by parts[kSpread] pinch-off volts.
    int x = x1;
    for (int k = 0; k < 2; ++k) {
        const double vp = parts[kVp] + parts[kSpread] * (k == 0 ? -0.5 : 0.5);
        const JfetParams q{.Vto = -vp, .Beta = parts[kIdss] * 1e-3 / (vp * vp), .Lambda = jfet::N2N5952.Lambda,
                           .Is = jfet::N2N5952.Is};
        const int inn = node(), inp = node(), y = node(), half = node(), gate = node();
        dk.addResistor(x, inn, 10e3);        // R5, R7
        dk.addResistor(inn, y, 10e3);        // R6, R8
        dk.addCapacitor(x, inp, 47e-9);      // C2, C3
        dk.addNjf(inp, gate, vb, q);         // Q1, Q2 2N5952
        dk.addResistor(inp, half, 10e3);     // R12, R13
        dk.addResistor(half, vb, 10e3);      // R14, R15
        dk.addCapacitor(half, gate, 10e-9);  // C5, C6
        dk.addResistor(g, gate, 470e3);      // R17, R18
        addOpAmp(dk, inp, inn, y, kTL072);   // IC1b, IC2a
        x = y;
    }

    // The mix: the shifted signal through R9 and the dry one through R10, out through C4
    const int mix = node(), out = node();
    dk.addResistor(x, mix, 10e3);        // R9 wet
    dk.addResistor(x1, mix, 10e3);       // R10 dry
    dk.addCapacitor(mix, out, 47e-9);    // C4
    dk.addResistor(out, gnd, 150e3);     // R11
    path.setOutput(out);
    path.addControl(g);
    path.addProbe("Bias line", vb);
}

// IC2b: a Schmitt trigger around half the supply (R21, R23, R22 from its output) that charges
// C10 through R24 and SPEED, R27; C10's voltage, through R20, is what it compares. C9 from the
// output back to the inverting input slows each flip over a few milliseconds. The gates' line
// gets C10's swing through R25, on the bias that trimmer R26 sets through R19; C8 holds it at
// AC ground. The audio circuit's gate networks (R17 and C5, R18 and C6) load the line, so
// they are here too, their capacitors to the bias line: where they sit at the LFO's rates.
LfoCircuit buildLfo(DKCircuit& dk, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const int vb = addBiasLine(dk, vcc, parts);
    const int p = node(), n = node(), nk = node(), o = node(), w24 = node(), m = node(), lug = node();
    dk.addResistor(vcc, p, 150e3);       // R21
    dk.addResistor(p, gnd, 150e3);       // R23
    dk.addResistor(o, p, 150e3);         // R22 hysteresis
    dk.addResistor(m, nk, 150e3);        // R20
    const int kick = dk.addVoltageSource(n, nk);  // LfoCircuit::kick, in series with R20
    dk.addCapacitor(n, o, 10e-9);        // C9
    addOpAmp(dk, p, n, o, kTL072);       // IC2b
    dk.addResistor(o, w24, 7.5e3);       // R24
    // R27 SPEED, 500k reverse log: from C10 to the wiper, its other lug unconnected
    const Pot speed = addPot(dk, m, w24, lug, 500e3);
    dk.addCapacitor(m, gnd, 10e-6);      // C10

    const int trim = node(), g = node();
    dk.addResistor(vb, trim, 250e3 - parts[kTrim] + 1.0);  // R26 trimmer, upper leg
    dk.addResistor(trim, gnd, parts[kTrim] + 1.0);         // R26, wiper to ground
    dk.addResistor(trim, g, 1e6);        // R19
    dk.addResistor(m, g, 3.9e6);         // R25
    dk.addCapacitor(g, vb, 47e-9);       // C8
    for (int k = 0; k < 2; ++k) {        // the gate networks' load
        const int gate = node();
        dk.addResistor(g, gate, 470e3);  // R17, R18
        dk.addCapacitor(gate, vb, 10e-9);  // C5, C6
    }
    return {.outputs = {g}, .knobs = {speed}, .kick = kick, .probes = {{{"Gate", g}}}};
}

}  // namespace

const PhaseModel phase45{
    .id = "phase45",
    .name = "Phase 45",
    .vcc = kVcc,
    // SPEED, rotation 1 fully clockwise: wiper at the unconnected lug, C10 through R24 alone
    .knobs = {{{.name = "Speed", .ohms = 500e3, .taper = kReverseAudio, .rotation = 0.5}}},
    .levelTrimDb = 2.8,  // phasetool loudness: a plucked riff, K-weighted, against the Phase 90's two modes
    .build = build,
    .buildLfo = buildLfo,
    .parts = {{{.name = "R26 trim, wiper to ground", .value = 59e3, .min = 5e3, .max = 245e3, .unit = "ohm"},
               {.name = "JFET pinch-off |Vp|", .value = -jfet::N2N5952.Vto, .min = 1.3, .max = 3.5, .unit = "V"},
               {.name = "JFET Idss", .value = 6.0, .min = 4.0, .max = 8.0, .unit = "mA"},
               {.name = "JFET spread of |Vp|", .value = 0.02, .min = 0.005, .max = 0.8, .unit = "V"},
               {.name = "Bias line (D1)", .value = 4.0, .min = 3.5, .max = 4.7, .unit = "V"}}},
};

}  // namespace phase::models
