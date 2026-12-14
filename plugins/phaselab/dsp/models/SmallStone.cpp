// Electro-Harmonix Small Stone, Issue J: a preamp, four phase stages and a mixer, swept
// by a triangle LFO. Each stage is a CA3094, an OTA and a Darlington follower on one chip: the
// OTA drives the follower's base (pin 1) into a capacitor from the stage's input, and takes
// its inverting input from the input and from the follower's output through 27k each, against
// 1k to Vbias: an all-pass whose corner is the OTA's transconductance over 28 C. Each OTA sees a
// thirtieth of the signal, where its tanh bends at a few hundred millivolts in: the Small Stone's
// grit. The mixer adds the preamp's output (R8) and the last stage's (R13).
//
// The LFO is a fifth CA3094 whose OTA charges C12 one way or the other, as the comparator Q3/Q4
// says. Its Darlington follows C12 into the stages' bias pins (through R24), and its collector
// draws that current from the comparator's input (through R18): the sweep turns over at two
// bias currents, so it is a triangle in C12's voltage, exponential in current (the bias pins
// are diodes), and its ends are set in current, not in volts. RATE sets IC5's own bias, the
// current that charges C12.
//
// COLOR (the Mode switch, down) has two poles: one feeds the last stage back to the preamp's
// input (through R11/R12, R10 and C6), deepening the notches and peaking between them; the
// other moves the comparator's thresholds apart (a wider, slower sweep).
//
// Circuit, values and designators: General Guitar Gadgets' drawing of an Issue J (JD Sleep,
// 2007) with the Issue J values from their project notes (R7, R12, R15, R42 4.7k, R11 3.3k,
// R23 7.5k; R35, IC4's 10k load, not fitted). Their parts list: RATE a 1M log pot, C12 33u, the
// CA3094s house-marked EH1048. The drawing labels the chips' pins 2 and 3 the other way round
// (GGG's notes); read as here, the stages are all-passes and the LFO runs, which the other
// reading gives neither. The CA3094: Intersil's data sheet (FN598).
//
// Left out: the supply's 470 ohm on Issue J (no capacitor after it in the drawing): an ideal
// 9 V. RATE's taper: the parts list says log, not which way it is wired; reverse log here, as
// the Phase 90's SPEED, so the rate spreads evenly over the knob.
//
// Circuits: the audio path in one, as COLOR feeds its end back to its start (with a loop gain
// near 1: a sample's delay in that loop would move its peaks). Its cost is the stages'
// Darlingtons: each one is one transistor here, fitted to the pair (kFollower), which halves
// it. The LFO's keeps both: there its collector's current, which the comparator senses, is
// the second transistor's alone.
//
// SPICE reference: reference/spice/smallstone.lib (same designators).
#include "Models.h"

namespace phase::models {

namespace {

constexpr double kVcc = 9.0;
constexpr double kClosed = 1e-3;  // the switch's closed contact (ohms)
constexpr double kHold = 1e9;     // addDarlington
constexpr int gnd = DKCircuit::ground;

// Part values the Guts panel may change (PhaseModel::parts), in this order.
enum { kGm, kR18, kC12, kR10 };

// The CA3094s' OTA, with the transconductance (at 100 uA) of parts[kGm].
OtaParams otaOf(const PartValues& parts) {
    OtaParams p = ota::CA3094;
    p.gain = parts[kGm] * 1e-3 / (100e-6 / (2.0 * p.Vt));
    return p;
}

// A CA3094's Darlington: Q12 from pin 1 to Q13's base, its collector through the chip's R1
// (2k) from pin 7; Q13 from pin 8 to pin 6, R2 (47k) across its base and emitter. Pin 1 is
// held by a gigohm: the OTA's output resistance is left out, and the capacitors alone leave it
// no DC path (the engine's linear network must have one at every node).
void addDarlington(DKCircuit& dk, int p1, int p6, int p7, int p8) {
    const int c12 = dk.addNode(), e12 = dk.addNode();
    dk.addResistor(p1, gnd, kHold);
    dk.addResistor(p7, c12, 2e3);
    dk.addNpn(c12, p1, e12, npn::N2N3904);
    dk.addNpn(p8, e12, p6, npn::N2N3904);
    dk.addResistor(e12, p6, 47e3);
}

// The Darlington of a stage, whose pins 7 and 8 are at the supply, as one transistor: only what
// its base and emitter do matters there. Fitted to the pair (two 2N3904s and R2, the engine's
// card equations, the collectors at 9 V and pin 6 at 3.6 V), from 0.06 to 0.8 mA (the stages
// run at 0.3 .. 0.5): its voltage within 0.3 mV, its base current within 0.5 nA. That is
// mostly Q12's leakage, about 0.2 uA, which a leakage term (Ise, Ne) follows: it offsets each
// OTA's input, and so makes the stages' even harmonics.
constexpr NpnParams kFollower{.Is = 2.419e-20, .Bf = 16960.0, .Br = 0.7371, .Vaf = 74.03, .Ise = 3.248e-8, .Ne = 19.07,
                              .Vt = 1.2412 * 0.0258646};

// A phase stage from `in`: Rin to pin 2, 6.8n to pin 1, 1k from pin 2 to Vbias (pin 3), 27k
// from pin 6 back to pin 2, `load` from pin 6 to ground (0: none). Returns pin 6.
int addStage(AudioPath& path, int in, int vb, double rin, double load, const OtaParams& ota) {
    DKCircuit& dk = path.dk();
    const int p1 = dk.addNode(), p2 = dk.addNode(), p6 = dk.addNode();
    dk.addResistor(in, p2, rin);
    dk.addCapacitor(in, p1, 6.8e-9);
    dk.addResistor(p2, vb, 1e3);
    path.addOta(vb, p2, p1, ota);
    dk.addResistor(p1, gnd, kHold);
    dk.addNpn(path.vcc(), p1, p6, kFollower);  // the Darlington
    dk.addResistor(p6, p2, 27e3);
    if (load > 0.0) dk.addResistor(p6, gnd, load);
    return p6;
}

void build(AudioPath& path, int in, const PartValues& parts) {
    DKCircuit& dk = path.dk();
    const int vcc = path.vcc();
    auto node = [&dk] { return dk.addNode(); };

    const int vb = node();
    dk.addResistor(vcc, vb, 15e3);       // R3
    dk.addResistor(vb, gnd, 10e3);       // R1
    dk.addCapacitor(vb, gnd, 33e-6);     // C1

    // the preamp: Q1 and Q2 a feedback pair, gain 1 + R42/R7 = 2
    const int n1 = node(), b1 = node(), k1 = node(), e1 = node(), o1 = node();
    dk.addResistor(in, n1, 100e3);       // R4
    dk.addCapacitor(n1, b1, 6.8e-9);     // C2
    dk.addResistor(vb, b1, 470e3);       // R5
    dk.addNpn(k1, b1, e1, npn::N2N5088);  // Q1
    dk.addResistor(vcc, k1, 10e3);       // R6
    dk.addPnp(o1, k1, vcc, pnp::N2N5087);  // Q2
    dk.addResistor(e1, gnd, 4.7e3);      // R7
    dk.addResistor(e1, o1, 4.7e3);       // R42
    path.addProbe("Q2 C", o1);

    // IC1 (C4, R25, R27, R30, R31), IC2 (C5, R28, R29, R32, R33), IC3 (C9, R41, R40, R38, R39),
    // IC4 (C8, R37, R36, R34; R35 not fitted)
    const OtaParams ota = otaOf(parts);
    const int s1 = node();
    dk.addCapacitor(o1, s1, 10e-6);      // C3
    int s = addStage(path, s1, vb, 30e3, 10e3, ota);
    path.addProbe("IC1 6", s);
    s = addStage(path, s, vb, 27e3, 10e3, ota);
    s = addStage(path, s, vb, 27e3, 10e3, ota);
    s = addStage(path, s, vb, 27e3, 0.0, ota);

    // the mix, to the output
    const int m = node(), out = node();
    dk.addResistor(o1, m, 30e3);         // R8
    dk.addResistor(s, m, 27e3);          // R13
    dk.addCapacitor(m, out, 0.1e-6);     // C7
    dk.addResistor(out, gnd, 470e3);     // R14

    // COLOR: IC4's output through R11/R12, R10 and C6 to the switch's common: down, to the
    // preamp's input (R9 shorted); up, to ground (R9 from the input to ground)
    const int f = node(), g = node(), h = node();
    dk.addResistor(s, f, 3.3e3);         // R11
    dk.addResistor(f, gnd, 4.7e3);       // R12
    dk.addResistor(f, g, parts[kR10]);   // R10
    dk.addCapacitor(g, h, 0.1e-6);       // C6
    dk.addResistor(n1, h, 270e3);        // R9
    path.addMode(dk.addResistor(h, n1, kClosed, true), DKCircuit::kOpen, kClosed);
    path.addMode(dk.addResistor(h, gnd, kClosed, true), kClosed, DKCircuit::kOpen);
    path.setOutput(out);
}

// The LFO: IC5's bias from the R22/R23 divider through RATE; its OTA charges C12, its inputs
// across the comparator: pin 3 on Q4's base (x), from which IC5's collector (pin 8) draws the
// stages' bias current through R18; pin 2 on Q4's collector (c), Q3's base. Its emitter drives
// the stages' bias pins (four diodes, here one of four times the area) through R24. COLOR's
// second pole: down, Q3's collector to C10 (R20 from x); up, R16 across R17. The kick in series
// with C12: a volt on IC5's base for a sample commits the comparator, which the middle of the
// swing leaves undecided (its two transistors' loop gain is far above 1 within a sample).
LfoCircuit buildLfo(DKCircuit& dk, int vcc, const PartValues& parts) {
    auto node = [&dk] { return dk.addNode(); };
    const int dv = node(), p5 = node(), lug = node();
    dk.addResistor(vcc, dv, 27e3);       // R22
    dk.addResistor(dv, gnd, 7.5e3);      // R23
    // R21 RATE, 1M: from pin 5 to the wiper, at the divider, its other lug unconnected
    const Pot rate = addPot(dk, p5, dv, lug, 1e6);

    const int p1 = node(), p6 = node(), bus = node(), x = node(), c = node();
    const OtaParams ota = otaOf(parts);
    dk.addOta(x, c, p1, p5, ota);        // IC5
    addDarlington(dk, p1, p6, vcc, x);
    const int kk = node();
    dk.addCapacitor(p1, kk, parts[kC12] * 1e-6);  // C12
    const int kick = dk.addVoltageSource(kk, gnd);
    dk.addResistor(p6, bus, 100.0);      // R24
    dk.addDiode(bus, gnd, {.Is = 4.0 * ota.Is, .N = ota.N, .Vt = ota.Vt});  // IC1..IC4's pin 5
    dk.addResistor(bus, gnd, kHold);     // the diodes alone leave the bus no DC path

    const int a = node(), b = node(), e = node(), d = node();
    dk.addResistor(vcc, a, 4.7e3);       // R15
    dk.addPnp(c, x, a, pnp::N2N5087);    // Q4
    dk.addPnp(b, c, a, pnp::N2N5087);    // Q3
    dk.addResistor(a, b, 15e3);          // R17
    dk.addResistor(a, e, 22e3);          // R16
    dk.addResistor(b, x, parts[kR18]);   // R18
    dk.addResistor(c, gnd, 27e3);        // R19
    dk.addResistor(x, d, 1.8e3);         // R20
    dk.addCapacitor(d, gnd, 0.1e-6);     // C10
    const int on = dk.addResistor(b, d, kClosed, true), off = dk.addResistor(b, e, kClosed, true);
    return {.knobs = {rate},
            .kick = kick,
            .bias = {.a = p6, .b = bus, .ohms = 100.0},
            .contacts = {{{.id = on, .up = DKCircuit::kOpen, .down = kClosed},
                          {.id = off, .up = kClosed, .down = DKCircuit::kOpen}}},
            .probes = {{{"C12", p1}, {"Q4 B", x}}}};
}

}  // namespace

const PhaseModel smallstone{
    .id = "smallstone",
    .name = "Small Stone",
    .vcc = kVcc,
    // RATE, rotation 1 fully clockwise: no resistance, IC5's bias the divider's alone
    .knobs = {{{.name = "Rate", .ohms = 1e6, .taper = kReverseAudio, .rotation = 0.5}}},
    .modes = {"NORMAL", "COLOR"},
    .levelTrimDb = 6.6,  // phasetool loudness: a plucked riff, K-weighted, against the Phase 90's two modes
    .build = build,
    .buildLfo = buildLfo,
    .parts = {{{.name = "CA3094 gm at 100 uA", .value = ota::kCA3094Gm * 1e3, .min = 1.65, .max = 2.75, .unit = "mS"},
               {.name = "R18 sweep current", .value = 1e3, .min = 470.0, .max = 2.2e3, .unit = "ohm"},
               {.name = "C12 LFO timing", .value = 33.0, .min = 10.0, .max = 100.0, .unit = "uF"},
               {.name = "R10 COLOR feedback", .value = 27e3, .min = 10e3, .max = 100e3, .unit = "ohm"}}},
};

}  // namespace phase::models
