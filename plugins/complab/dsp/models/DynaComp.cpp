// MXR Dyna Comp, and the Ross Compressor made from it. An emitter follower drives a CA3080, an
// OTA whose gain is the current into its bias pin. A phase splitter takes its output to the
// output jack and, in both phases, to a detector: two transistors that discharge C9 on the peaks.
// C9's voltage, through Q5, SENSITIVITY (or SUSTAIN) and R23, is that bias current, so a loud note
// turns the gain down at once and R18 brings it back over a second or so.
//
// The Ross filters the bias lines the Dyna Comp leaves bare, has 220p across its input, 2N5088s
// for the 2N3904s and a 100k LEVEL for the 50k OUTPUT.
//
// The pickup's side of the OTA (its inverting input) gets the whole signal, the other all but
// 2k / 17k of it: the attack of a loud note still overdrives the pair, which is the pedal's click.
//
// SPICE reference: reference/spice/dynacomp.lib and ross.lib (same designators), which give the
// sources and what is left out: Keen's added parts, the OTA's input currents.
#include "Models.h"

namespace comp::models {

namespace {

// Part values the Guts panel may change (CompModel::parts), in this order.
enum { kTrim, kC9, kR18, kGain };

// The CA3080's output limits at `vcc`: 1.2 V from V+ and 0.5 V from V- (Intersil's FN475), the
// clamp's diodes 0.6 V past the voltages they go to at the OTA's currents.
constexpr ClampParams otaSwing(double vcc) { return {.vHigh = vcc - 1.8, .vLow = 1.1}; }

CompCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts, bool isRoss) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const NpnParams q = withGain(isRoss ? npn::N2N5088 : npn::N2N3904, parts[kGain]);

    const int v3 = node();
    dk.addResistor(vcc, v3, 56e3);  // R1  Vbias
    dk.addResistor(v3, gnd, 27e3);  // R2

    // Q1: input follower
    const int i1 = node(), b1 = node(), e1 = node();
    int c1 = vcc;
    if (isRoss) dk.addCapacitor(in, gnd, 220e-12);  // C12
    dk.addCapacitor(in, i1, 10e-9);  // C2
    dk.addResistor(i1, b1, 10e3);    // R4
    if (isRoss) {
        const int bf = node();
        dk.addResistor(b1, bf, 470e3);   // R5a
        dk.addResistor(bf, v3, 470e3);   // R5b
        dk.addCapacitor(bf, gnd, 1e-6);  // C13
        c1 = node();
        dk.addResistor(vcc, c1, 10e3);   // R24
        dk.addCapacitor(c1, gnd, 1e-6);  // C14
    } else {
        dk.addResistor(b1, v3, 1e6);  // R5
    }
    dk.addNpn(c1, b1, e1, q);      // Q1
    dk.addResistor(e1, gnd, 10e3); // R6

    // the OTA's inputs: the signal on one, and through the trimmer's 2k, against R12 and C4, on
    // the other
    const int p2 = node(), p3 = node(), tw = node(), ac = node();
    dk.addCapacitor(e1, p2, 1e-6);  // C3
    dk.addResistor(p2, gnd, 1e6);   // R7
    dk.addResistor(p3, gnd, 1e6);   // R8
    addTrimmer(dk, p2, tw, p3, 2e3, 2e3 * parts[kTrim]);  // R9, R10
    if (isRoss) {
        const int tf = node();
        dk.addResistor(tw, tf, 220e3);   // R11a
        dk.addResistor(tf, vcc, 220e3);  // R11b
        dk.addCapacitor(tf, gnd, 1e-6);  // C15
    } else {
        dk.addResistor(vcc, tw, 470e3);  // R11
    }
    dk.addResistor(p3, ac, 15e3);    // R12
    dk.addCapacitor(p3, ac, 10e-9);  // C4
    dk.addCapacitor(ac, gnd, 1e-6);  // C5

    // the OTA
    const int abc = node(), o = node();
    dk.addOta(p3, p2, o, abc, ota::CA3080);  // U1
    dk.addClamp(o, otaSwing(9.0));
    dk.addResistor(o, v3, 150e3);   // R13
    dk.addCapacitor(o, v3, 1e-9);   // C6

    // Q2: phase splitter
    const int c2 = node(), e2 = node();
    dk.addNpn(c2, o, e2, q);         // Q2
    dk.addResistor(vcc, c2, 10e3);   // R15
    dk.addResistor(e2, gnd, 10e3);   // R14

    // the detector: a transistor per phase, its base held above -0.6 V by a diode
    const int cv = node();
    auto detector = [&](int from) {
        const int b = node();
        dk.addCapacitor(from, b, 10e-9);         // C7 / C8
        dk.addDiode(gnd, b, diode::D1N914);      // D1 / D2
        dk.addResistor(b, gnd, 1e6);             // R16 / R17
        dk.addNpn(cv, b, gnd, q);                // Q3 / Q4
    };
    detector(c2);
    detector(e2);
    dk.addResistor(vcc, cv, parts[kR18]);        // R18
    dk.addCapacitor(cv, gnd, parts[kC9] * 1e-6); // C9
    const int e5 = node(), s1 = node();
    dk.addNpn(vcc, cv, e5, q);                   // Q5
    const Pot sensitivity = addRheostatToA(dk, e5, s1, 500e3);  // R19, 500k
    dk.addResistor(s1, abc, 27e3);               // R23
    // only junctions hold this branch (Q5's and the bias pin's): a path to ground, as SPICE's gmin
    dk.addResistor(abc, gnd, 1e9);

    // output
    const int o1 = node(), o2 = node(), out = node();
    dk.addCapacitor(e2, o1, 50e-9);  // C10
    dk.addResistor(o1, o2, 10e3);    // R20
    const Pot output = addPot(dk, o2, out, gnd, isRoss ? 100e3 : 50e3);  // R21, R22
    return {.out = out,
            .control = cv,
            .knobs = {output, sensitivity},
            .probes = {{{"C9", cv}, {"Q1 E", e1}, {"OTA out", o}, {"Q2 E", e2}}}};
}

CompCircuit buildDynaComp(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    return build(dk, in, vcc, parts, false);
}
CompCircuit buildRoss(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    return build(dk, in, vcc, parts, true);
}

// The OTA's gain goes as the current into its bias pin: C9's voltage, less Q5's and the pin's
// junctions, over SENSITIVITY and R23.
double gain(double c9, const PartValues&) { return c9 > 1.25 ? c9 - 1.2 : 0.05; }

constexpr PartSpec kTrimPart{.key = "ota_trimmer", .name = "OTA trimmer", .value = 0.5, .min = 0.0, .max = 1.0};
constexpr PartSpec kC9Part{.key = "c9_detector", .name = "C9 detector", .value = 10.0, .min = 1.0, .max = 47.0,
                           .unit = "uF"};
constexpr PartSpec kR18Part{.key = "r18_release", .name = "R18 release", .value = 150e3, .min = 10e3, .max = 470e3,
                            .unit = "ohm"};

}  // namespace

const CompModel dynaComp{
    .id = "dynacomp",
    .name = "Dyna Comp",
    .knobs = {{{.name = "Output", .ohms = 50e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Sensitivity", .ohms = 500e3, .taper = kLinear, .rotation = 0.6}}},
    .build = buildDynaComp,
    .gain = gain,
    .parts = {{kTrimPart, kC9Part, kR18Part,
               {.key = "gain_bf_all_five", .name = "Gain (Bf, all five)", .value = npn::N2N3904.Bf, .min = 50.0,
                .max = 1200.0}}},
};

const CompModel ross{
    .id = "ross",
    .name = "Ross Comp",
    .knobs = {{{.name = "Level", .ohms = 100e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Sustain", .ohms = 500e3, .taper = kReverseAudio, .rotation = 0.6}}},
    .levelTrimDb = -2.2,
    .build = buildRoss,
    .gain = gain,
    .parts = {{kTrimPart, kC9Part, kR18Part,
               {.key = "gain_bf_all_five", .name = "Gain (Bf, all five)", .value = npn::N2N5088.Bf, .min = 50.0,
                .max = 1200.0}}},
};

}  // namespace comp::models
