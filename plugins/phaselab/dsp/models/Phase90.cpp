// MXR Phase 90: four JFET all-pass stages between an input buffer and a PNP mixer, on a 5 V
// bias line, swept by an op-amp relaxation oscillator. The Mode switch is the feedback
// resistor R15, from the last stage back into the second: open in the Script version (1974),
// in in the Block logo version, where it makes the sweep resonate.
//
// Circuit and designators: General Guitar Gadgets' trace of the Script version (with R15 for
// the Block), the same topology as the circuit Eichas et al. model (DAFx-14). Its op-amps are
// LM741s, Q5 a 2N4125 (a 2N3906 here, as in GGG's kit). Left out: the power filter and the
// bypass switching. The bias line (zener D2 behind R16, bypassed by C6 10u) is an ideal 5.0 V
// source here: what GGG measured on their replica, a 5.1 V zener at its low current.
//
// SPICE reference: reference/spice/phase90.lib (same designators).
#include "Models.h"
#include "OpAmp.h"

namespace phase::models {

namespace {

constexpr double kVcc = 9.0, kVb = 5.0;
// LM741 on 9 V: the output swings to about 1.3 V from either rail (the clamp's diodes add
// their drop to these).
constexpr ClampParams k741{.vHigh = kVcc - 2.0, .vLow = 2.0, .Is = 1e-14};

// Part values the Guts panel may change (PhaseModel::parts), in this order.
enum { kTrim, kVp, kIdss, kSpread, kQ5Gain, kR15 };

// The bias line: D2 and R16, an ideal source that follows the supply.
int addBiasLine(DKCircuit& dk, int vcc) {
    const int vb = dk.addNode();
    dk.addVcvs(vb, DKCircuit::ground, vcc, DKCircuit::ground, kVb / kVcc);  // D2, R16, C6
    return vb;
}

AudioCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const int vb = addBiasLine(dk, vcc), gate = node();

    // IC1: input buffer, biased to the line through R2
    const int n1 = node(), a = node(), x1 = node();
    dk.addResistor(in, n1, 10e3);        // R1
    dk.addCapacitor(n1, a, 10e-9);       // C1
    dk.addResistor(a, vb, 470e3);        // R2
    addFollower(dk, a, x1, k741);        // IC1

    // IC2..IC5: all-pass stages. The input through R7..R10 to the inverting input, R11..R14
    // back from the output; through C2..C5 to the non-inverting input, which R3..R6 and the
    // JFET's channel Q1..Q4 tie to the bias line. A matched set, spread by parts[kSpread]
    // pinch-off volts from the first to the last.
    const double spread[4] = {-0.5, -1.0 / 6.0, 1.0 / 6.0, 0.5};
    int x = x1, inn2 = -1;
    for (int k = 0; k < 4; ++k) {
        const double vp = parts[kVp] + parts[kSpread] * spread[k];
        const JfetParams q{.Vto = -vp, .Beta = parts[kIdss] * 1e-3 / (vp * vp), .Lambda = jfet::N2N5952.Lambda,
                           .Is = jfet::N2N5952.Is};
        const int inn = node(), inp = node(), y = node();
        dk.addResistor(x, inn, 10e3);    // R7..R10
        dk.addResistor(inn, y, 10e3);    // R11..R14
        dk.addCapacitor(x, inp, 47e-9);  // C2..C5
        dk.addResistor(inp, vb, 22e3);   // R3..R6
        dk.addNjf(inp, gate, vb, q);     // Q1..Q4 2N5952
        addOpAmp(dk, inp, inn, y, k741); // IC2..IC5
        if (k == 1) inn2 = inn;
        x = y;
    }
    const int x4 = x;
    // R15: Block feedback, from the last stage into the second's inverting input (the switch)
    const int r15 = dk.addResistor(x4, inn2, DKCircuit::kOpen, true);

    // Q5: inverting summing stage, the emitter on the bias line: the dry signal through R27
    // and the phase-shifted one through R24, R26 from the collector back to the base
    const int b5 = node(), c5 = node(), o1 = node(), out = node();
    dk.addResistor(x4, b5, 150e3);       // R24 wet
    dk.addResistor(x1, b5, 150e3);       // R27 dry
    dk.addResistor(c5, b5, 150e3);       // R26 feedback
    dk.addPnp(c5, b5, vb, withGain(pnp::N2N3906, parts[kQ5Gain]));  // Q5
    dk.addResistor(c5, gnd, 56e3);       // R28 collector load
    dk.addCapacitor(c5, o1, 47e-9);      // C9 output coupling
    dk.addResistor(o1, gnd, 150e3);      // R29
    dk.addResistor(o1, out, 10e3);       // R30
    return {.out = out,
            .controls = {gate},
            .mode = r15,
            .modeOhms = {DKCircuit::kOpen, parts[kR15]},
            .probes = {{{"Q5 C", c5}}}};
}

// IC6: a Schmitt trigger around the bias line (R23, R25) whose output charges C7 through R20
// and SPEED, R21; C7's voltage, through R19, is what it compares. C8 from the output back to
// the inverting input slows each flip over a few milliseconds, so it does not tick. The gates
// get C7's swing through R18, on the bias that trimmer R22 sets through R17; C10 holds them at
// AC ground. C7 charges and discharges exponentially, towards rails that sit at different
// distances from the bias line: the curved, uneven sweep Eichas et al. measured.
LfoCircuit buildLfo(DKCircuit& dk, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const int vb = addBiasLine(dk, vcc);
    const int p = node(), n = node(), nk = node(), o = node(), w20 = node(), m = node(), lug = node();
    dk.addResistor(vb, p, 150e3);        // R23
    dk.addResistor(o, p, 470e3);         // R25 hysteresis
    dk.addResistor(m, nk, 150e3);        // R19
    const int kick = dk.addVoltageSource(n, nk);  // LfoCircuit::kick, in series with R19
    dk.addCapacitor(n, o, 10e-9);        // C8
    addOpAmp(dk, p, n, o, k741);         // IC6
    dk.addResistor(o, w20, 4.7e3);       // R20
    // R21 SPEED, 500k reverse log: from C7 to the wiper, its other lug unconnected
    const Pot speed = addPot(dk, m, w20, lug, 500e3);
    dk.addCapacitor(m, gnd, 15e-6);      // C7

    const int trim = node(), g = node();
    dk.addResistor(vb, trim, 250e3 - parts[kTrim] + 1.0);  // R22 trimmer, upper leg
    dk.addResistor(trim, gnd, parts[kTrim] + 1.0);         // R22, wiper to ground
    dk.addResistor(trim, g, 1e6);        // R17
    dk.addResistor(m, g, 3.9e6);         // R18
    dk.addCapacitor(g, vb, 47e-9);       // C10
    return {.outputs = {g}, .knobs = {speed}, .kick = kick, .probes = {{{"Gate", g}}}};
}

}  // namespace

const PhaseModel phase90{
    .id = "phase90",
    .name = "Phase 90",
    .vcc = kVcc,
    // SPEED, rotation 1 fully clockwise: wiper at the unconnected lug, C7 through R20 alone
    .knobs = {{{.name = "Speed", .ohms = 500e3, .taper = kReverseAudio, .rotation = 0.5}}},
    .modes = {"SCRIPT", "BLOCK"},
    .levelTrimDb = 0.0,
    .build = build,
    .buildLfo = buildLfo,
    .parts = {{{.name = "R22 trim, wiper to ground", .value = 103e3, .min = 5e3, .max = 245e3, .unit = "ohm"},
               {.name = "JFET pinch-off |Vp|", .value = -jfet::N2N5952.Vto, .min = 1.3, .max = 3.5, .unit = "V"},
               {.name = "JFET Idss", .value = 6.0, .min = 4.0, .max = 8.0, .unit = "mA"},
               {.name = "JFET spread of |Vp|", .value = 0.02, .min = 0.005, .max = 0.8, .unit = "V"},
               {.name = "Q5 gain (Bf)", .value = pnp::N2N3906.Bf, .min = 50.0, .max = 400.0},
               {.name = "R15 Block feedback", .value = 22e3, .min = 10e3, .max = 100e3, .unit = "ohm"}}},
};

}  // namespace phase::models
