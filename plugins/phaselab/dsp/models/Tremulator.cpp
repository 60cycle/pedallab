// Demeter TRM-1 Tremulator: an optical tremolo. A gain-of-2 op-amp stage (IC3) and, after it,
// DEPTH: a 50k pot from the signal to a VTL5C1 vactrol's cell, its wiper the output. The cell
// is lit by the vactrol's LED, which the LFO drives, so the level dips each time the LED comes
// on: at full DEPTH the output is the pot over the cell, at none the signal itself.
//
// The LFO: IC2A a comparator with hysteresis (R4 into its + input, R8 back from its output
// through R7), IC2B an integrator (C1, through R6 and SPEED) of its square wave: a triangle,
// between thresholds R4/R8 of the square wave's swing either side of the half supply, so its
// rate is the integrator's, 1 / (0.33 (R6 + SPEED) C1). IC1 amplifies the triangle 22 times
// (R2/R3) into its rails, a clipped triangle that lights the LED through R17 and the trimmer:
// dark at the bottom (below the LED's 1.5 V), brightest at the top. The trimmer sets how
// bright. R3 returns IC1's feedback current, about 30 uA, into the half supply (R5/R9, 50k,
// held by C2): at the slow end the reference follows it, by 0.85 V either way at 1 Hz, which
// slows the LFO to 0.96 Hz where the integrator alone would give 1.2.
//
// Circuit, values and designators: the drawing by Tasa (2006, corrected by "monkeyxx") that
// Effects Layouts and Tagboard Effects publish with their verified layouts; the pots from
// those layouts (SPEED B500k, DEPTH B50k: linear); the trimmer 5k. Op-amps: LF442 (IC2),
// LF351 (IC1), TL061 (IC3), all as the labs' op-amp (core/dsp/OpAmp.h). The VTL5C1: PerkinElmer's
// data sheet (VactrolParams fitted to its curves: see kVactrol).
//
// Left out: D1/D2, back-to-back 4.3 V zeners across the square wave: they would hold it to
// about 5 V either side of the half supply, but on 9 V the op-amp reaches 3.1 V; the supply's
// reverse diode, filter and the footswitch's LED. The supply is an ideal 9 V.
//
// SPICE reference: reference/spice/tremulator.lib (same designators).
#include "Models.h"
#include "OpAmp.h"

namespace phase::models {

namespace {

constexpr double kVcc = 9.0;
constexpr int gnd = DKCircuit::ground;
// LF442, LF351, TL061 on 9 V: the output about 1.4 V from either rail.
constexpr ClampParams kSwing{.vHigh = kVcc - 2.0, .vLow = 2.0, .Is = 1e-14};
// IC2A's gain-bandwidth (core/dsp/OpAmp.h): a tenth of the LF442's 1 MHz. Its flip has one
// solution in every sample: its loop, 10k times the 0.07 of its output that R7, R8 and R4 return,
// through R1's 10k, is 0.07 S, against the pole's capacitor's 2 C fs, 0.28 S at 88.2 kHz. It
// flips in about 0.1 ms; the LFO's period is 50 ms and more.
constexpr double kComparatorGbw = 100e3;
// The VTL5C1's LED: 1 mA at 1.46 V, 10 mA at 1.55 V (the data sheet's input characteristics;
// its series resistance, a few ohms, left out: the circuit drives it through 1k and more).
constexpr DiodeParams kLed{.Is = 5.9e-20, .N = 1.511};

// The VTL5C1's cell (VactrolCell): m, tau and beta fitted to the data sheet's curves (PerkinElmer),
// its resistance against the LED's current after 24 h at 40 mA (curve 2, the response tests'
// condition, within x1.13 rms) and its four response curves (turn-on and turn-off at 10 and
// 40 mA): x1.6 rms over all 64 points. The turn-offs are within 20 %. Lit from the dark it
// starts faster than the data sheet's cell (5.8k against 39k after 0.94 ms at 10 mA, 2.4k
// against 7.5k at 2.8 ms): the traps that hold a real cell back are left out. Its sensitivity
// is the part's, the resistance at 1 mA: 20k, the table's typical, puts it within 16 % of the
// typical curve (25 C, dark-adapted) from 0.5 to 37 mA. In the circuit it sees 0 to 2 mA,
// ramped over about 20 ms and more, where its 5 ms lag at low light is what counts.
constexpr VactrolParams kVactrol{.m = 1.833, .tau = 4.96e-3, .beta = 1.094e5};

// Part values the Guts panel may change (PhaseModel::parts), in this order.
enum { kTrim, kCellOhms, kC1 };

// The VTL5C1's cell, its sensitivity set by its settled resistance at 1 mA.
VactrolParams vactrol(const PartValues& parts) {
    VactrolParams p = kVactrol;
    // the generation at 1 mA that settles there: g / tau + beta g^2
    const double g = 1.0 / parts[kCellOhms] - 1.0 / p.darkOhms;
    p.sens = g / p.tau + p.beta * g * g;
    return p;
}

// IC3 (gain 2, biased by R13/R14) into DEPTH, the vactrol's cell from its far end to ground.
void build(AudioPath& path, int in, const PartValues& parts) {
    DKCircuit& dk = path.dk();
    auto node = [&dk] { return dk.addNode(); };
    const int vcc = path.vcc();
    const int p3 = node(), vb = node(), n3 = node(), o3 = node(), x = node(), a = node(), l = node(), out = node();
    dk.addCapacitor(in, p3, 47e-9);    // C3
    dk.addResistor(p3, vb, 1e6);       // R12
    dk.addResistor(vcc, vb, 100e3);    // R14
    dk.addResistor(vb, gnd, 100e3);    // R13
    dk.addCapacitor(vb, gnd, 4.7e-6);  // C4
    addOpAmp(dk, p3, n3, o3, kSwing);  // IC3
    dk.addResistor(o3, n3, 10e3);      // R10
    dk.addResistor(n3, vb, 10e3);      // R11
    dk.addResistor(o3, x, 1.8e3);      // R15
    dk.addCapacitor(x, a, 1e-6);       // C5
    dk.addResistor(a, gnd, 100e3);     // R16
    // DEPTH, rotation 1 fully clockwise: the wiper at the cell
    path.setKnob(kDepth, addPot(dk, l, out, a, 50e3));
    path.addVactrol(l, gnd, vactrol(parts));
    path.addProbe("IC3 6", o3);
    path.setOutput(out);
}

LfoCircuit buildLfo(DKCircuit& dk, int vcc, const PartValues& parts) {
    auto node = [&dk] { return dk.addNode(); };
    const int vb = node(), ni = node(), kk = node(), tri = node(), sp = node(), sq = node(), z = node();
    const int r6 = node(), lug = node(), n1 = node(), o1 = node(), t = node(), la = node();
    dk.addResistor(vcc, vb, 100e3);    // R5
    dk.addResistor(vb, gnd, 100e3);    // R9
    dk.addCapacitor(vb, gnd, 4.7e-6);  // C2
    // IC2B, the integrator; the kick in series with C1
    addOpAmp(dk, vb, ni, tri, kSwing);
    dk.addCapacitor(ni, kk, parts[kC1] * 1e-6);  // C1
    const int kick = dk.addVoltageSource(kk, tri);
    // SPEED, rotation 1 fully clockwise: no resistance, R6 alone
    const Pot speed = addPot(dk, r6, ni, lug, 500e3);
    dk.addResistor(z, r6, 33e3);       // R6
    // IC2A, the comparator, with a pole (core/dsp/OpAmp.h)
    addOpAmp(dk, sp, vb, sq, kSwing, kComparatorGbw);
    dk.addResistor(tri, sp, 8.2e3);    // R4
    dk.addResistor(z, sp, 100e3);      // R8
    dk.addResistor(sq, z, 10e3);       // R7
    // IC1 and the LED
    addOpAmp(dk, tri, n1, o1, kSwing);
    dk.addResistor(vb, n1, 4.7e3);     // R3
    dk.addResistor(o1, n1, 100e3);     // R2
    dk.addResistor(o1, t, 1e3);        // R17
    dk.addResistor(t, la, parts[kTrim] + 1.0);  // the trimmer
    dk.addDiode(la, gnd, kLed);
    return {.knobs = {speed},
            .kick = kick,
            .led = {.a = o1, .b = t, .ohms = 1e3},
            .probes = {{{"IC1 6", o1}, {"Vref", vb}}}};
}

}  // namespace

const PhaseModel tremulator{
    .id = "tremulator",
    .name = "Tremulator",
    .vcc = kVcc,
    // both linear, as the layouts give them (B500k, B50k)
    .knobs = {{{.name = "Speed", .ohms = 500e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Depth", .ohms = 50e3, .taper = kLinear, .rotation = 0.7}}},
    .levelTrimDb = -0.2,  // phasetool loudness: a plucked riff, K-weighted, against the Phase 90's two modes
    .build = build,
    .buildLfo = buildLfo,
    // the trimmer from its end stop (a few tens of ohms: the panel's scale is log) to 5k
    .parts = {{{.name = "Trimmer (LED current)", .value = 2.5e3, .min = 50.0, .max = 5e3, .unit = "ohm"},
               {.name = "VTL5C1 at 1 mA", .value = 20e3, .min = 5e3, .max = 80e3, .unit = "ohm"},
               {.name = "C1 LFO timing", .value = 4.7, .min = 2.2, .max = 10.0, .unit = "uF"}}},
};

}  // namespace phase::models
