// Dan Armstrong Orange Squeezer: 82k and a JFET (Q2) to an AC ground divide the signal, an op-amp
// amplifies what is left 23 times, and a germanium diode charges C7 to that output's peaks: C7 is
// Q2's gate, so a loud note turns the JFET on and the signal down. Q1 makes the voltage Q2's
// source sits at, set by a trimmer: how far the gate has to rise before anything happens.
//
// The pedal has no knobs, only that trimmer and one for the output level inside: the level is
// VOLUME here, the bias trimmer is in the Guts.
//
// SPICE reference: reference/spice/squeezer.lib (same designators), which gives the source. The
// JFETs and the trimmer's setting come from the DC voltages measured in one (core/dsp/Transistors.h).
#include "Models.h"
#include "OpAmp.h"

namespace comp::models {

namespace {

// Part values the Guts panel may change (CompModel::parts), in this order.
enum { kBiasTrimmer, kPinchOff, kIdss, kC7, kR12 };

constexpr double kR2 = 82e3;

JfetParams jfetFor(const PartValues& parts) {
    return withPinchOff(jfet::N2N5457, parts[kPinchOff], parts[kIdss] * 1e-3);
}

CompCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const JfetParams j = jfetFor(parts);

    // the divider: R2 against Q2's channel
    const int a = node(), d = node(), g = node(), s = node(), f = node(), det = node();
    dk.addCapacitor(in, a, 47e-9);   // C1
    dk.addResistor(a, d, kR2);       // R2
    dk.addNjf(d, g, s, j);           // Q2
    dk.addResistor(d, s, 1e9);       // the drain's DC path while the channel is off
    dk.addCapacitor(d, f, 2.2e-9);   // C2  half the drain's signal to the gate: a straighter channel
    dk.addResistor(f, g, 470e3);     // R3
    dk.addResistor(g, det, 470e3);   // R6

    // the bias: Q1 and R5 a current source into the trimmer
    const int s1 = node();
    dk.addNjf(vcc, s, s1, j);        // Q1
    dk.addResistor(s1, s, 2.4e3);    // R5
    dk.addCapacitor(s, gnd, 4.7e-6); // C3
    dk.addResistor(s, gnd, parts[kBiasTrimmer]);  // R7

    // the amplifier
    const int p = node(), m = node(), o = node(), n = node(), v = node();
    dk.addCapacitor(d, p, 47e-9);    // C4
    dk.addResistor(vcc, p, 390e3);   // R4
    dk.addResistor(p, gnd, 470e3);   // R8
    addOpAmp(dk, p, m, o, opAmpSwing(9.0));  // IC1, half a 4558
    dk.addResistor(o, m, 220e3);     // R9
    dk.addResistor(m, n, 10e3);      // R10
    dk.addCapacitor(n, gnd, 4.7e-6); // C5
    dk.addCapacitor(o, v, 4.7e-6);   // C6

    // the detector
    const int dd = node();
    dk.addResistor(v, dd, 1.5e3);    // R11
    dk.addDiode(dd, det, diode::D1N34A);  // D1  1N100
    dk.addCapacitor(det, gnd, parts[kC7] * 1e-6);  // C7
    dk.addResistor(det, gnd, parts[kR12]);         // R12

    const int out = node();
    const Pot volume = addPot(dk, v, out, gnd, 10e3);  // R13, the output trimmer
    return {.out = out,
            .control = g,
            .controlRef = s,
            .knobs = {volume},
            .probes = {{{"Q2 S", s}, {"Q1 S", s1}, {"Q2 G", g}, {"IC1 out", o}}}};
}

// R2 against the channel, 2 Beta (vgs - Vto) siemens for a small signal.
double gain(double vgs, const PartValues& parts) {
    const JfetParams j = jfetFor(parts);
    const double on = vgs - j.Vto;
    return on > 0.0 ? 1.0 / (1.0 + kR2 * 2.0 * j.Beta * on) : 1.0;
}

}  // namespace

const CompModel squeezer{
    .id = "squeezer",
    .name = "Squeezer",
    .knobs = {{{.name = "Volume", .ohms = 10e3, .taper = kLinear, .rotation = 0.5}}},
    .levelTrimDb = -5.9,
    .build = build,
    .gain = gain,
    .parts = {{{.key = "r7_bias_trimmer", .name = "R7 bias trimmer", .value = 4.2e3, .min = 1e3, .max = 10e3,
                .unit = "ohm"},
               {.key = "q1_q2_pinch_off", .name = "Q1, Q2 pinch-off", .value = -jfet::N2N5457.Vto, .min = 0.8,
                .max = 5.0, .unit = "V"},
               {.key = "q1_q2_idss", .name = "Q1, Q2 Idss", .value = 5.0, .min = 1.0, .max = 9.0, .unit = "mA"},
               {.key = "c7_detector", .name = "C7 detector", .value = 4.7, .min = 0.47, .max = 22.0, .unit = "uF"},
               {.key = "r12_release", .name = "R12 release", .value = 100e3, .min = 22e3, .max = 1e6,
                .unit = "ohm"}}},
};

}  // namespace comp::models
