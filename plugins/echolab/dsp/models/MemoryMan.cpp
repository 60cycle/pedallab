// Electro-Harmonix Deluxe Memory Man (EH-7850, 1978): two MN3005s in a row, up to 530 ms, and a
// clock an LFO sweeps for chorus or vibrato. LEVEL is the gain of the first op-amp, which the whole
// pedal, dry sound included, goes through. The mix of it and the repeats, lifted in the treble, is
// squeezed by half an NE570, filtered, delayed, made up for in level, filtered twice and stretched
// by the other half.
//
// Circuit, values and designators: New Sensor's own drawing of the reissue, "Deluxe Memory Man
// EC2000", reference drawing of 9/7/95 (H.D., Howard Davis, who designed the original): the same
// circuit as the 1978 one on Mn3005s. It draws R25 on the wrong side of R26: here as traced from the
// board (madbean's Skoolie), as the unity gain it is trimmed to needs. The trimmers are set by
// Davis' calibration sheet of 1 August 1978: GAIN 1 for as much out of the first chip's amplifier as
// goes into the chip; BIAS 1 and 2 in the middle of the chips' range; GAIN 2, as madbean's
// notes have it, so the repeats take off at three quarters of FEEDBACK.
//
// The clock is a CD4047 round C43, DELAY and R61. A 1N4001 lies across C43 as a varactor,
// through 1 nF on either side, its bias the LFO. Solved in ngspice, that network stretches the
// period by 5.5 % for each volt less on the diode, over most of DELAY's travel: a swing of 10 % at
// full DEPTH, as the calibration sheet asks. The period itself is the sheet's (8 to 10 us with
// DELAY down, 120 to 140 up), not the simulation's: it depends on the chip's insides.
//
// Left out: the overload lamp Q1, the clock's feedthrough (BAL trimmed), the supplies' ripple.
//
// SPICE reference: reference/spice/memoryman.lib (same designators).
#include <algorithm>

#include "Models.h"

namespace echo::models {

namespace {

// Everything hangs below ground: the regulator's -15 V, what the op-amps get of it behind R52, half.
constexpr double kA = -15.0, kB = -14.8, kC = -7.5;
constexpr ClampParams kSwing{.vHigh = -2.0, .vLow = kB + 2.0};
constexpr ClampParams kNe570{.vHigh = -2.0, .vLow = kB + 1.2};

// Part values the Guts panel may change (EchoModel::parts), in this order.
enum { kBias1, kGain1, kBias2, kGain2, kC43, kRectCaps };

// A node at a fixed voltage, by way of `low`, a node at kB, and not of a source of its own: each source is a row more
// in the solver's products, a node costs nothing.
int fixedAt(DKCircuit& dk, int low, double volts) {
    const int n = dk.addNode();
    dk.addVcvs(n, gnd, low, gnd, volts / kB);
    return n;
}

// addOpAmp() (core/dsp/OpAmp.h) for one that hangs below ground, its clamp raised until the lower rail is at 2 V: only
// between rails above ground does the solver take a clamp's voltage as it is, without asking its limit.
void addOpAmpBelow(DKCircuit& dk, int low, int inp, int inn, int out, const ClampParams& swing) {
    const int a = dk.addNode(), b = dk.addNode(), o = dk.addNode(), lift = fixedAt(dk, low, 2.0 - swing.vLow);
    dk.addVcvs(a, lift, inp, inn, 10e3);
    dk.addResistor(a, b, 10e3);
    dk.addClamp(b, {.vHigh = swing.vHigh - swing.vLow + 2.0, .vLow = 2.0});
    dk.addVcvs(o, gnd, b, lift, 1.0);
    dk.addResistor(o, out, 50);
}

// A copy of a node's voltage, which does not feel what hangs on it, as EchoPath::carry gives another circuit.
int copyOf(DKCircuit& dk, int node) {
    const int copy = dk.addNode();
    dk.addVcvs(copy, gnd, node, gnd, 1.0);
    return copy;
}

// U3A, U4A and the like: a follower with gain 1 + rf / rg, whose network's foot is a capacitor.
struct Gain {
    double rf, rg, farads;
};
// Two poles, R - R - C with the first joint's capacitor from the output (Sallen and Key).
int addLowPass(DKCircuit& dk, int low, int in, int joint, double r1, double r2, const Gain& gain) {
    const int p = dk.addNode(), n = dk.addNode(), foot = dk.addNode(), out = dk.addNode();
    dk.addResistor(in, joint, r1);
    dk.addCapacitor(joint, out, 2.7e-9);
    dk.addResistor(joint, p, r2);
    dk.addCapacitor(p, gnd, 2.7e-9);
    dk.addResistor(out, n, gain.rf);
    dk.addResistor(n, foot, gain.rg);
    if (gain.farads > 0.0)
        dk.addCapacitor(foot, gnd, gain.farads);
    else
        dk.addResistor(foot, gnd, 1.0);
    addOpAmpBelow(dk, low, p, n, out, kSwing);
    return out;
}

// Two circuits, each with a half of the NE570. A circuit of op-amps alone costs the solver nearly as much as one with
// a compander's half, whose gain cell is always at work, and beside that an op-amp between its rails costs little. So
// every op-amp is with one half or the other: with the compressor as many as leave that circuit at four ports, the
// most that the solver's shortest steps take, and the rest with the expander.
// Where an op-amp drives the next, that one has a copy of its output: the op-amp does not feel it.
void build(EchoPath& path, const PartValues& parts) {
    const auto node = [&path] { return path.dk().addNode(); };

    // Circuit 0, up to BLEND.
    int low = path.supply(kB), ref = fixedAt(path.dk(), low, kB + kCompanderRef);
    const int c = fixedAt(path.dk(), low, kC);

    // U1A, its gain LEVEL.
    int dry = -1;
    {
        DKCircuit& dk = path.dk();
        const int in = path.guitar();
        const int a = node(), inv = node(), w = node();
        dry = node();
        dk.addResistor(in, gnd, 2.2e6);      // R1
        dk.addCapacitor(in, a, 0.1e-6);      // C1
        dk.addResistor(a, inv, 100e3);       // R2
        dk.addCapacitor(inv, dry, 27e-12);   // C2
        dk.addResistor(inv, w, 22e3);        // R3
        path.setKnob(kGain, addRheostat(dk, w, dry, 1e6));  // LEVEL
        addOpAmpBelow(dk, low, c, inv, dry, kSwing);
        path.setDry(dry);
    }

    // From the first chip to the second, U2B.
    {
        DKCircuit& dk = path.dk();
        const int o1 = path.fromChip(0, mn3005(-kA, kA)), bias = fixedAt(dk, low, parts[kBias2]);
        const int o = node(), a = node(), inv = node(), out = node();
        dk.addResistor(o1, o, 2.4e3);        // R22, R23: one output at a time
        dk.addResistor(o, gnd, 100e3);       // R24
        dk.addCapacitor(o, a, 1e-6);         // C15
        dk.addResistor(a, inv, 100e3);       // R25
        dk.addResistor(inv, out, 39e3 + parts[kGain1] * 1e3);  // R26, GAIN 1
        addOpAmpBelow(dk, low, bias, inv, out, kSwing);
        path.toChip(1, out);
        path.addProbe("MN3005 no. 2, pin 7", out);
    }

    // The second chip's output, U3A and the first filter, U3B.
    int filtered = -1;
    {
        DKCircuit& dk = path.dk();
        const int o1 = path.fromChip(1, mn3005(-kA, kA));
        const int o = node(), a = node(), inv = node(), u3a = node(), out = node();
        dk.addResistor(o1, o, 2.5e3);        // BAL, 5k in the middle: one output at a time
        dk.addResistor(o, gnd, 100e3);       // R27
        dk.addCapacitor(o, a, 0.22e-6);      // C33
        dk.addResistor(a, inv, 680e3);       // R48
        dk.addResistor(inv, out, 100e3 + parts[kGain2] * 1e3);  // R47, GAIN 2
        // U3A without a clamp: it stays within 1.9 V of half the supply, 3 V and more from its rails, whatever goes
        // into the chip. That gives 3.3 V at most either way of its middle, R48 and R47 pass 0.27 of it at most, and
        // C33, charged to one end when it goes to the other, doubles it at most.
        dk.addVcvs(u3a, gnd, c, inv, 10e3);
        dk.addResistor(u3a, out, 50);
        // R46, R45, C31, C32; R43, R44, C30
        filtered = addLowPass(dk, low, out, node(), 16e3, 16e3, {33.2e3, 24.3e3, 4.7e-6});
    }

    // The second filter, U4A, and the expander.
    int wet = -1;
    {
        DKCircuit& dk = path.dk();
        const int f = copyOf(dk, filtered);
        const int a = node(), pin14 = node(), pin11 = node(), pin12 = node();
        wet = node();
        dk.addResistor(f, a, 470.0);         // R42
        dk.addCapacitor(a, gnd, 47e-9);      // C29
        // R41, R40, C27, C28; R38, R39, C26
        const int out = addLowPass(dk, low, a, node(), 15e3, 16e3, {15e3, 39e3, 4.7e-6});
        dk.addCapacitor(out, pin14, 4.7e-6); // C25
        path.addCompander({.ref = ref, .low = low, .rectifier = pin14, .cell = pin14, .resistor = pin11, .summing = pin12},
                          parts[kRectCaps] * 1e-6);  // C23
        dk.addResistor(pin11, wet, 7.5e3);   // R34
        dk.addResistor(pin12, low, 11e3);    // R37
        addOpAmpBelow(dk, low, ref, pin12, wet, kNe570);
        path.addProbe("NE570 pin 10", wet);
    }

    // The repeats' treble cut U4B, BLEND, the output.
    {
        DKCircuit& dk = path.dk();
        const int d = copyOf(dk, dry), w = copyOf(dk, wet);
        const int p = node(), n = node(), o = node(), t = node(), top = node(), end = node(), wiper = node(), out = node();
        dk.addResistor(w, p, 100e3);         // R33
        dk.addCapacitor(p, gnd, 1e-6);       // C21
        dk.addResistor(w, n, 240e3);         // R32
        dk.addResistor(n, o, 180e3);         // R31
        dk.addCapacitor(n, o, 150e-12);      // C19
        dk.addResistor(o, t, 330e3);         // R30
        dk.addCapacitor(t, n, 120e-12);      // C20
        addOpAmpBelow(dk, low, p, n, o, kSwing);
        dk.addCapacitor(o, top, 22e-6);      // C18
        dk.addCapacitor(d, end, 47e-6);      // C3
        dk.addResistor(end, gnd, 47e3);      // R28
        path.setKnob(kMix, addPot(dk, top, wiper, end, 10e3));  // BLEND
        dk.addResistor(wiper, out, 150.0);   // R29
        path.setOutput(out);
    }

    // Circuit 1, from there to the first chip: FEEDBACK, and U1B, which adds the repeats to the signal, R4 and C4
    // its treble lift.
    path.next();
    low = path.supply(kB), ref = fixedAt(path.dk(), low, kB + kCompanderRef);
    int mixed = -1;
    {
        DKCircuit& dk = path.dk();
        const int d = path.carry(0, dry), w = path.carry(0, wet);
        const int a = node(), top = node(), wiper = node(), b = node(), p = node(), n = node(), foot = node();
        mixed = node();
        dk.addCapacitor(w, a, 0.47e-6);      // C22
        dk.addResistor(a, top, 1e3);         // R35
        dk.addCapacitor(top, gnd, 47e-9);    // C24
        path.setKnob(kRepeats, addPot(dk, top, wiper, gnd, 10e3));  // FEEDBACK
        dk.addCapacitor(wiper, b, 22e-9);    // C5
        dk.addResistor(b, p, 100e3);         // R5
        dk.addResistor(d, p, 100e3);         // R4
        dk.addCapacitor(d, p, 1.2e-9);       // C4
        dk.addResistor(mixed, n, 200e3);     // R6
        dk.addResistor(n, foot, 200e3);      // R7
        dk.addCapacitor(foot, gnd, 1e-6);    // C17
        addOpAmpBelow(dk, low, p, n, mixed, kSwing);
    }

    // The compressor, the filter U2A, the first chip's input and its bias.
    {
        DKCircuit& dk = path.dk();
        const int bias = fixedAt(dk, low, parts[kBias1]);
        const int m = copyOf(dk, mixed);
        const int pin6 = node(), pin5 = node(), pin7 = node(), pin3 = node(), mid = node();
        dk.addCapacitor(m, pin6, 0.22e-6);   // C7
        dk.addResistor(pin6, pin5, 68e3);    // R9
        dk.addCapacitor(pin7, pin3, 4.7e-6); // C8
        path.addCompander({.ref = ref, .low = low, .rectifier = pin3, .cell = pin3, .resistor = pin6, .summing = pin5},
                          parts[kRectCaps] * 1e-6);  // C6
        dk.addResistor(pin5, mid, 68e3);     // R11
        dk.addCapacitor(mid, gnd, 10e-6);    // C9
        dk.addResistor(mid, pin7, 68e3);     // R8
        addOpAmpBelow(dk, low, ref, pin5, pin7, kNe570);
        const int joint = node(), a = node(), pin = node();
        dk.addResistor(joint, gnd, 51e3);    // R12
        // R10, R13, C10, C11; R14, R15
        const int out = addLowPass(dk, low, pin7, joint, 24e3, 16e3, {33e3, 33e3, 0.0});
        dk.addResistor(out, a, 1e3);         // R16
        dk.addCapacitor(a, gnd, 33e-9);      // C13
        dk.addCapacitor(a, pin, 1e-6);       // C14
        dk.addResistor(pin, bias, 82e3);     // R20, BIAS 1
        path.toChip(0, pin);
        path.addProbe("NE570 pin 7", pin7);
        path.addProbe("U2A pin 1", out);
        path.addProbe("MN3005 no. 1, pin 7", pin);
    }
}

// The LFO: the comparator U5A and the integrator U5B, about a tap of the supply (R55, R54, R53), its
// C39 for chorus or C40 for vibrato; DEPTH takes a part of the triangle, C41 rounds it off.
// Here its supply is the 15 V, ground the regulator's -15.
LfoCircuit buildLfo(DKCircuit& dk, int vcc, const PartValues&) {
    const auto node = [&dk] { return dk.addNode(); };
    const ClampParams swing = opAmpSwing(-kA);
    constexpr double kBandwidth = 10e3;  // slow enough to follow the comparator's flip (OpAmp.h)
    const int x = node(), y = node(), plus = node(), comp = node(), inv = node(), tri = node(), minus = node();
    dk.addResistor(vcc, x, 15e3);            // R55
    dk.addResistor(x, y, 3.3e3);             // R54
    dk.addResistor(y, gnd, 13e3);            // R53
    dk.addCapacitor(y, vcc, 1e-6);           // C38
    dk.addResistor(comp, plus, 910e3);       // R56
    dk.addResistor(tri, plus, 120e3);        // R58
    const int kick = dk.addVoltageSource(minus, x);
    addOpAmp(dk, plus, minus, comp, swing, kBandwidth);
    dk.addResistor(comp, inv, 910e3);        // R57
    LfoCircuit l;
    l.ref = y;
    l.kick = kick;
    int contact = 0;
    for (const double farads : {2.2e-6, 0.47e-6}) {  // C39, C40, and S2
        const int s = node();
        dk.addCapacitor(inv, s, farads);
        const bool chorus = contact == 0;
        l.contacts[(size_t)contact++] = {dk.addResistor(s, tri, kClosed, true), chorus ? kClosed : kOpen, chorus ? kOpen : kClosed};
    }
    addOpAmp(dk, x, inv, tri, swing);
    const int wiper = node();
    l.out = node();
    l.depth = addPot(dk, tri, wiper, y, 100e3);  // DEPTH
    dk.addResistor(wiper, l.out, 7.5e3);     // R59
    dk.addCapacitor(l.out, y, 2.2e-6);       // C41
    return l;
}

double clock(double t, double volts, const PartValues& parts) {
    constexpr double kShort = 9e-6, kLong = 130e-6, kSweep = 0.055;
    return 240.0 / parts[kC43] / ((kShort + t * (kLong - kShort)) * (1.0 - kSweep * volts));
}

double fade(double t) { return std::min(1.0, 2.5 * t); }  // echotool repeats

}  // namespace

const EchoModel memoryman{
    .id = "memoryman",
    .name = "Warble 78",
    .knobs = {{{.name = "Delay", .ohms = 100e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Feedback", .ohms = 10e3, .taper = kAudio, .rotation = 0.45},
               {.name = "Blend", .ohms = 10e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Level", .ohms = 1e6, .taper = kAudio, .rotation = 0.5},
               {.name = "Chorus/Vibrato", .ohms = 100e3, .taper = kLinear, .rotation = 0.3}}},
    .modes = {"CHORUS", "VIBRATO"},
    .levelTrimDb = -2.5,
    .build = build,
    .stages = 2 * 4096,
    .clock = clock,
    .buildLfo = buildLfo,
    .lfoVcc = -kA,
    .fade = fade,
    .parts = {{{.key = "bias_1", .name = "BIAS 1, MN3005 no. 1", .value = -7.9, .min = -9.5, .max = -6.3, .unit = "V"},
               {.key = "gain_1", .name = "GAIN 1 trimmer", .value = 59.0, .min = 0.0, .max = 100.0, .unit = "kohm"},
               {.key = "bias_2", .name = "BIAS 2, MN3005 no. 2", .value = -7.9, .min = -9.5, .max = -6.3, .unit = "V"},
               {.key = "gain_2", .name = "GAIN 2 trimmer", .value = 90.0, .min = 0.0, .max = 100.0, .unit = "kohm"},
               {.key = "c43", .name = "C43 clock", .value = 240.0, .min = 120.0, .max = 480.0, .unit = "pF"},
               {.key = "c6_c23", .name = "C6, C23 compander", .value = 1.0, .min = 0.22, .max = 10.0, .unit = "uF"}}},
};

}  // namespace echo::models
