// Boss DM-2, 1981: one MN3005, 20 to 300 ms. The input is lifted in the treble and squeezed by half an
// NE571, filtered steeply at about 3 kHz (Q2), delayed, filtered again (Q3, Q4) and stretched by
// the other half. The repeats go back to the compressor's summing node, through INTENSITY and the
// same filters every time round: each is darker than the last. The output amplifier adds them to the
// guitar (ECHO is their level only) and takes the lift back out.
//
// Circuit, values and designators: Aion FX's Amethyst (its documentation: "a direct adaptation of
// the original DM-2 with no modifications"), but INTENSITY linear as in the pedal, where Aion
// recommends a log pot. The NE571: onsemi's data sheet. The MN3005: Matsushita's.
//
// The clock is an MN3101, three inverters round C17 with its resistor on a chip: 4.4 R C a period, as
// a CMOS oscillator's, plus what the inverters themselves take, set so the shortest delay is the
// 20 ms Boss gives. The CLOCK trimmer then sits where the longest is 300 ms (6.8 kHz, Aion's
// setting), near the middle of its travel. The TIME knob turns REPEAT RATE the other way round:
// up is longer.
//
// The MN3005's gain is a part of its own, because its data sheet leaves it 4 dB either way and the
// expander doubles whatever it is: at the sheet's typical one the repeats come back 4 dB under
// the note and run away only from 9; Aion's build does at 12 o'clock. Here 2 dB above typical,
// where the first repeat, ECHO up, is as loud as the note, which is what a compander is set for.
//
// Left out: the bias network's own movement (47 uF), the electronic bypass, the clock's
// feedthrough (CANCEL trimmed: its two halves equal).
//
// SPICE reference: reference/spice/dm2.lib (same designators).
#include <algorithm>
#include <cmath>

#include "Models.h"

namespace echo::models {

namespace {

constexpr double kVa = 8.75;  // 9 V behind D1, a Schottky diode
constexpr double kVb = kVa / 2.0;
constexpr double kVc = 8.68;  // the line's supply, behind R36
// How near ground the NE571's op-amps get, less a clamp's 0.6 V: 1.2 V and its last bit more. The solver then
// takes their voltage as it is all the way down to here (DKCircuit::limitOf()), not from halfway up to the
// other rail, which their 3 V at rest is under.
constexpr double kSwingLow = 1.2 + 0x1p-52;
constexpr ClampParams kNe571{.vHigh = kVa - 2.0, .vLow = kSwingLow};

// Part values the Guts panel may change (EchoModel::parts), in this order.
enum { kBias, kChipGain, kClockTrim, kFeedback, kRectCaps };

// A follower on its own emitter resistor, the last stage of each filter.
void addEmitterFollower(DKCircuit& dk, int va, int base, int emitter) {
    dk.addNpn(va, base, emitter, npn::N2N5088);
    dk.addResistor(emitter, gnd, 10e3);
}

// A fixed voltage out of `va`, the circuit's one supply: a source more would be a row more in the solver's products.
int fixedAt(DKCircuit& dk, int va, double volts) {
    const int node = dk.addNode();
    dk.addVcvs(node, gnd, va, gnd, volts / kVa);
    return node;
}

// `node` again, on a source of its own: what EchoPath::carry() makes of a node of an earlier circuit, for
// one of this circuit.
int copyOf(DKCircuit& dk, int node) {
    const int copy = dk.addNode();
    dk.addVcvs(copy, gnd, node, gnd, 1.0);
    return copy;
}

void build(EchoPath& path, const PartValues& parts) {
    const auto node = [&path] { return path.dk().addNode(); };

    // Circuit 0: the input buffer Q1 and IC1A, whose treble lift is R4 and C4.
    int dry = -1;
    {
        DKCircuit& dk = path.dk();
        const int in = path.guitar();
        const int va = path.supply(kVa), vb = fixedAt(dk, va, kVb);
        const int a = node(), base = node(), e = node(), s = node(), t = node(), inv = node();
        dry = node();
        dk.addResistor(in, gnd, 1e6);       // RPD
        dk.addResistor(in, a, 10e3);        // R1
        dk.addCapacitor(a, base, 47e-9);    // C2
        dk.addResistor(vb, base, 470e3);    // R2
        addEmitterFollower(dk, va, base, e);  // Q1, R3
        dk.addCapacitor(e, s, 1e-6);        // C3
        dk.addCapacitor(s, t, 6.8e-9);      // C4
        dk.addResistor(t, inv, 10e3);       // R4
        dk.addResistor(s, inv, 47e3);       // R5
        dk.addResistor(inv, dry, 47e3);     // R6
        dk.addCapacitor(inv, dry, 100e-12); // C5
        addOpAmp(dk, vb, inv, dry, opAmpSwing(kVa));  // IC1A
        path.setDry(dry);
        path.addProbe("Q1 emitter", e);
    }

    // Circuit 1: the line's output, the filters Q3 and Q4, the expander IC2B; INTENSITY, ECHO and the output
    // amplifier IC1B, which would take as many solver steps in a circuit of their own.
    path.next();
    int back = -1;
    {
        DKCircuit& dk = path.dk();
        const int va = path.supply(kVa), vb = fixedAt(dk, va, kVb), vc = fixedAt(dk, va, kVc);
        const int ref = fixedAt(dk, va, kCompanderRef);
        BbdParams chip = mn3005(kVc);
        chip.gain *= std::pow(10.0, parts[kChipGain] / 20.0);
        const int o1 = path.fromChip(0, chip), o2 = node(), o = node();
        dk.addResistor(o1, vc, 100e3);      // R19
        dk.addResistor(o2, vc, 100e3);      // R18
        dk.addResistor(o1, o, 5e3);         // CANCEL, 10k in the middle
        dk.addResistor(o, o2, 5e3);
        const int f1 = node(), f2 = node(), b3 = node(), e3 = node(), f4 = node(), b4 = node(), e4 = node();
        dk.addResistor(o, f1, 10e3);        // R20
        dk.addCapacitor(f1, gnd, 2.2e-9);   // C19
        dk.addResistor(f1, f2, 10e3);       // R21
        dk.addCapacitor(f2, e3, 33e-9);     // C20
        dk.addResistor(f2, b3, 10e3);       // R22
        dk.addCapacitor(b3, gnd, 1e-9);     // C21
        addEmitterFollower(dk, va, b3, e3);   // Q3, R23
        dk.addResistor(e3, f4, 10e3);       // R24
        dk.addCapacitor(f4, e4, 39e-9);     // C22
        dk.addResistor(f4, b4, 10e3);       // R25
        dk.addCapacitor(b4, gnd, 330e-12);  // C23
        addEmitterFollower(dk, va, b4, e4);   // Q4, R26
        const int pin14 = node(), pin12 = node(), wet = node();
        dk.addCapacitor(e4, pin14, 10e-6);  // C24
        path.addCompander({.ref = ref, .rectifier = pin14, .cell = pin14, .resistor = wet, .summing = pin12},
                          parts[kRectCaps] * 1e-9);  // C25
        addOpAmp(dk, ref, pin12, wet, kNe571);
        path.addProbe("Q4 emitter", e4);
        path.addProbe("NE571 pin 10", wet);

        const int w = copyOf(dk, wet), d = path.carry(0, dry);
        const int top = node(), fw = node(), vw = node(), x = node(), inv = node(), mix = node(), t = node();
        const int c = node(), out = node();
        back = node();
        dk.addCapacitor(w, top, 1e-6);      // C27
        path.setKnob(kRepeats, addPot(dk, top, fw, gnd, 50e3));  // FEEDBACK
        dk.addCapacitor(fw, back, 100e-9);  // C28
        dk.addResistor(back, ref, parts[kFeedback]);  // R27, into the compressor's summing node (circuit 2)
        path.setKnob(kMix, addPot(dk, top, vw, gnd, 50e3));      // VOLUME
        dk.addResistor(vw, x, 47e3);        // R28
        dk.addCapacitor(x, inv, 1e-6);      // C29
        dk.addResistor(d, inv, 47e3);       // R29
        dk.addResistor(inv, mix, 47e3);     // R31
        dk.addCapacitor(inv, mix, 100e-12); // C30
        dk.addResistor(inv, t, 10e3);       // R30
        dk.addCapacitor(t, mix, 6.8e-9);    // C31
        addOpAmp(dk, vb, inv, mix, opAmpSwing(kVa));  // IC1B
        dk.addCapacitor(mix, c, 1e-6);      // C32
        dk.addResistor(c, out, 470.0);      // R32
        dk.addResistor(out, gnd, 100e3);    // R33
        path.setOutput(out);
    }

    // Circuit 2: the compressor IC2A, the filter Q2, the line's input and its bias.
    path.next();
    {
        DKCircuit& dk = path.dk();
        const int va = path.supply(kVa), ref = fixedAt(dk, va, kCompanderRef), bias = fixedAt(dk, va, parts[kBias]);
        const int d = path.carry(0, dry), b = path.carry(1, back);
        const int pin6 = node(), pin5 = node(), pin7 = node(), pin3 = node(), m = node();
        dk.addCapacitor(d, pin6, 10e-6);    // C6
        dk.addResistor(b, pin5, parts[kFeedback]);  // R27
        dk.addCapacitor(pin7, pin3, 10e-6); // C11
        path.addCompander({.ref = ref, .rectifier = pin3, .cell = pin3, .resistor = pin6, .summing = pin5},
                          parts[kRectCaps] * 1e-9);  // C9
        dk.addResistor(pin5, m, 10e3);      // R8
        dk.addCapacitor(m, gnd, 10e-6);     // C7
        dk.addResistor(m, pin7, 10e3);      // R9
        addOpAmp(dk, ref, pin5, pin7, kNe571);
        const int f1 = node(), f2 = node(), b2 = node(), e2 = node(), pin = node();
        dk.addResistor(pin7, f1, 10e3);     // R10
        dk.addCapacitor(f1, gnd, 6.8e-9);   // C12
        dk.addResistor(f1, f2, 10e3);       // R11
        dk.addCapacitor(f2, e2, 82e-9);     // C13
        dk.addResistor(f2, b2, 10e3);       // R12
        dk.addCapacitor(b2, gnd, 330e-12);  // C14
        addEmitterFollower(dk, va, b2, e2);   // Q2, R13
        dk.addCapacitor(e2, pin, 1e-6);     // C15
        dk.addResistor(pin, bias, 100e3);   // R14, BIAS and C16
        path.toChip(0, pin);
        path.addProbe("NE571 pin 7", pin7);
        path.addProbe("Q2 emitter", e2);
        path.addProbe("MN3005 pin 7", pin);
    }
}

// The MN3101: C17 and R17's node, with the CLOCK trimmer and R15 beside R16 and the DELAY pot, all of
// it in at t = 1.
double clock(double t, double, const PartValues& parts) {
    constexpr double kC17 = 100e-12, kInverters = 2.1e-6;
    const double a = parts[kClockTrim] * 1e3 + 10e3, b = 18e3 + t * 1e6;
    return 1.0 / (4.4 * (a * b / (a + b)) * kC17 + kInverters);
}

// INTENSITY's pot into R27, and what the chip, the filters and the expander make of it, between a
// low note's loop gain and the 1.2 kHz the pedal takes off at (echotool repeats).
double fade(double t) { return std::min(1.0, 1.3 * t * 22.0 / (22.0 + 50.0 * t * (1.0 - t))); }

}  // namespace

const EchoModel dm2{
    .id = "dm2",
    .name = "Dark 81",
    .knobs = {{{.name = "Repeat rate", .ohms = 1e6, .taper = kLinear, .rotation = 0.5},
               {.name = "Intensity", .ohms = 50e3, .taper = kLinear, .rotation = 0.45},
               {.name = "Echo", .ohms = 50e3, .taper = kLinear, .rotation = 0.5}}},
    .build = build,
    .stages = 4096,
    .clock = clock,
    .fade = fade,
    .parts = {{{.key = "bias", .name = "BIAS, MN3005 pin 7", .value = 4.1, .min = 3.3, .max = 4.9, .unit = "V"},
               {.key = "chip_gain", .name = "MN3005 gain, against typical", .value = 2.0, .min = -4.0, .max = 4.0, .unit = "dB"},
               {.key = "clock_trim", .name = "CLOCK trimmer", .value = 477.0, .min = 200.0, .max = 1000.0, .unit = "kohm"},
               {.key = "r27", .name = "R27 feedback", .value = 22e3, .min = 10e3, .max = 47e3, .unit = "ohm"},
               {.key = "c9_c25", .name = "C9, C25 compander", .value = 220.0, .min = 47.0, .max = 2200.0, .unit = "nF"}}},
};

}  // namespace echo::models
