// Shin-ei Uni-Vibe (1968): a three-transistor preamp whose last transistor splits the signal,
// four phase stages, and a mixer; swept by a lamp that lights four LDRs. Each phase stage is a
// Darlington whose collector and emitter drive the next stage's input, through a capacitor
// and through an LDR: an all-pass of opposite outputs (the collector's slightly the stronger),
// each stage's capacitor different (15n, 220n, 470p, 4.7n), so the notches sit apart and move
// unevenly. Q10 buffers the result into the mixer: the Mode switch takes it alone (VIBRATO) or
// mixed with the preamp's output (CHORUS, two notches).
//
// The LFO is a phase-shift oscillator around a Darlington follower (Q11, Q12) whose RC network
// gives a little voltage gain; SPEED is a dual rheostat in two of its legs. INTENSITY takes a
// part of its swing to the lamp driver Q13, whose emitter resistors (R48 and trimmer TR1) set
// the lamp's idle current: the lamp's filament heats and cools behind the current, the LDRs'
// resistance follows its light with their own lag (core/dsp/Optics.h).
//
// Circuit, values and designators: R.G. Keen's NeoVibe (geofex.com), a copy of the original
// "as manufactured by Unicord", checked against Darabundit, Wedelich and Bischoff's drawing of
// an original (DAFx-19, "Digital grey box model of the Uni-Vibe effects pedal"). Supplies as
// DAFx-19 gives them for the original: 17 V for the signal, 21 V for the LFO and lamp (half-
// wave rectified and filtered; ideal sources here). Transistors: Keen's 2N5088 for Q1 and 2N3904
// for the rest (the original's 2SC539 and 2SC828). The lamp: the original's 28 V 40 mA bulb
// (Keen). The Volume pot is at full: its 100k track is the load.
//
// Where they differ: Keen's speed legs R42, R43 are 4.7k, which tops the LFO out at 4.3 Hz;
// originals have 4.7k or 1.8k .. 2.2k, and the one DAFx-19 measured reached 7.6 Hz, which 2.2k
// gives (7.4 Hz). R50, Q13's base to ground, is select-on-test (Keen: 47k, 100k .. 330k, or
// open, until the trimmer reaches the right glow): open here, TR1 at 0, the brightest idle the
// driver gives this lamp; dimmer, and no fit to DAFx-19's measurements holds.
//
// The lamp's speed and the LDRs are fitted to what DAFx-19 measured on the original's cells:
// each one's range and mean over the knobs (Table 1), LDR1's swing at 4 Hz (Figure 8); the
// notch's sweep at 1.9 Hz is then where their noise spectrogram has it (Figure 9). How:
// docs/models.md.
//
// Circuits: the audio path in two, split at the second Darlington's base (Q6), which C9 (220n)
// drives from Q5's collector: the first circuit ends with a copy of Q6's bias network. Each
// Darlington's first transistor runs at microamps, where its base current is mostly leakage
// (exponential in its base voltage); at the other bases, which the LDRs and small phasing caps
// leave at up to megohms, a split would lose the distortion that current makes there. The mixer
// loads Q3's emitter through C18 and R35, and so, through Q3's collector, the first phase stage:
// the first circuit has a copy of the mixer, fed the wet signal as it was a sample before
// (AudioPath::later). Against SPICE of the whole circuit: within 0.1 dB, 0.1 % rms in the time
// domain; a third less CPU than one circuit.
//
// SPICE reference: reference/spice/univibe.lib (same designators).
#include "Models.h"

namespace phase::models {

namespace {

constexpr double kVcc = 17.0, kLfoVcc = 21.0;
constexpr double kClosed = 1e-3;  // the Mode switch's closed contact (ohms)
constexpr int gnd = DKCircuit::ground;
constexpr double kHold = 1e9;  // addDarlington
constexpr double kDecay = 0.005;  // the LDRs' release (s): CdS cells lose conductance fast

// Part values the Guts panel may change (PhaseModel::parts), in this order.
enum { kTrim, kLampAmps, kLegs, kLampTau, kCellOhms, kRise };

// The four LDRs: LDR1's sensitivity (ohms in the lamp's rated light) is parts[kCellOhms], the
// others' in proportion; each its own slope (resistance ~ light^-gamma, the light at 550 nm).
struct Cell {
    double ohms, gamma;
};
constexpr Cell kCells[4] = {{1.0, 0.537}, {0.437, 0.570}, {0.471, 0.588}, {0.336, 0.630}};

PhotocellParams cell(const PartValues& parts, int k) {
    return {.ohms = parts[kCellOhms] * kCells[k].ohms, .gamma = kCells[k].gamma, .darkOhms = 20e6,
            .attack = parts[kRise] * 1e-3, .release = kDecay};
}

// Q6/Q7's input as the first circuit sees it: R19 from the base to the divider R20/R21, C10
// bootstrapping the divider from the emitter, a follower of 0.985 (SPICE, at the operating
// point; a source here).
void addInputCopy(DKCircuit& dk, int vcc, int base) {
    const int b = dk.addNode(), e = dk.addNode();
    dk.addResistor(base, b, 100e3);
    dk.addResistor(vcc, b, 100e3);
    dk.addResistor(b, gnd, 47e3);
    dk.addCapacitor(b, e, 1e-6);
    dk.addVcvs(e, gnd, base, gnd, 0.9846);
}
// A Darlington of two transistors: the first's emitter drives the second's base, a node that
// touches nothing but junctions, which the circuit's linear part must not leave floating. A
// gigohm across the second's base and emitter holds it (SPICE puts its gmin, a picosiemens,
// across every junction); 0.6 nA, against microamps of base current.
void addDarlington(DKCircuit& dk, int c1, int c2, int b, int e) {
    const int m = dk.addNode();
    dk.addNpn(c1, b, m, npn::N2N3904);
    dk.addNpn(c2, m, e, npn::N2N3904);
    dk.addResistor(m, e, kHold);
}

// A phase stage's network, from a transistor's collector and emitter into the next input: the
// capacitor Cp from the collector, the emitter's 1u block, the LDR, 4.7k.
void addAllPass(AudioPath& path, int c, int e, int next, double cp, const PartValues& parts, int ldr) {
    DKCircuit& dk = path.dk();
    const int l = dk.addNode(), m = dk.addNode();
    dk.addCapacitor(c, next, cp);
    dk.addCapacitor(e, l, 1e-6);
    path.addCell(l, m, cell(parts, ldr));
    dk.addResistor(m, next, 4.7e3);
}

// The mixer, from the wet signal (after C17) and the dry (Q3's emitter): CHORUS takes the wet
// through R36 mixed with the dry (through C18 and R35), VIBRATO the wet through R37 over R38. The
// switch into the Volume pot, at full: its 100k track to ground. Returns the output.
int addMixer(AudioPath& path, int wet, int dry) {
    DKCircuit& dk = path.dk();
    const int d18 = dk.addNode(), mc = dk.addNode(), mv = dk.addNode(), out = dk.addNode();
    dk.addCapacitor(dry, d18, 1e-6);   // C18
    dk.addResistor(d18, mc, 100e3);    // R35
    dk.addResistor(wet, mc, 100e3);    // R36
    dk.addResistor(wet, mv, 47e3);     // R37
    dk.addResistor(mv, gnd, 220e3);    // R38
    const int chorus = dk.addResistor(mc, out, kClosed, true);
    const int vibrato = dk.addResistor(mv, out, DKCircuit::kOpen, true);
    dk.addResistor(out, gnd, 100e3);   // Volume, at full
    path.addMode(chorus, kClosed, DKCircuit::kOpen);
    path.addMode(vibrato, DKCircuit::kOpen, kClosed);
    return out;
}

void build(AudioPath& path, int in, const PartValues& parts) {
    DKCircuit* dk = &path.dk();
    auto node = [&dk] { return dk->addNode(); };
    int vcc = path.vcc();

    // Q1, Q2: two common-emitter stages, DC feedback from Q2's emitter to Q1's base (R4); Q3
    // splits the signal, its emitter back to Q1's (R9 over R8): a gain of 2.5 from the input
    // jack at Q3's emitter, opposite at its collector
    const int n1 = node(), b1 = node(), e1 = node(), c1 = node(), vf = node(), c2 = node(), e2 = node();
    const int c3 = node(), e3 = node();
    dk->addResistor(in, n1, 22e3);       // R2
    dk->addResistor(n1, gnd, 47e3);      // R3
    dk->addCapacitor(n1, b1, 1e-6);      // C1
    dk->addResistor(b1, e2, 1.2e6);      // R4
    dk->addResistor(vcc, vf, 100e3);     // R5
    dk->addCapacitor(vf, gnd, 1e-6);     // C3
    dk->addResistor(vf, c1, 1.2e6);      // R7
    dk->addNpn(c1, b1, e1, npn::N2N5088);  // Q1
    dk->addNpn(c2, c1, e2, npn::N2N3904);  // Q2
    dk->addResistor(e2, gnd, 6.8e3);     // R6
    dk->addCapacitor(e2, gnd, 1e-6);     // C2
    dk->addResistor(vcc, c2, 47e3);      // R10
    dk->addCapacitor(c2, gnd, 330e-12);  // C4
    dk->addNpn(c3, c2, e3, npn::N2N3904);  // Q3
    dk->addResistor(vcc, c3, 4.7e3);     // R11
    dk->addResistor(e3, e1, 3.3e3);      // R9
    dk->addResistor(e1, gnd, 1.2e3);     // R8

    // The mixer's load on Q3's emitter, a copy of it from the wet signal (the model's header)
    addMixer(path, path.later(0), e3);

    // Phase stage 1: C5 15n, C6 and LDR1 and R15 into Q4's base; then the Darlington stages,
    // each into the next: Q4/Q5 (C9 220n, C8, LDR2, R16), Q6/Q7 (C12 470p, C11, LDR3, R27),
    // Q8/Q9 (C15 4.7n, C14, LDR4, R28). Each Darlington: R13 from its base to the divider
    // R14/R12 (R19 R20/R21, R25 R26/R24), C7 (C10, C13) bootstrapping it from the emitter; the
    // second transistor's collector and emitter loaded by 4.7k each (R18/R17, R22/R23, R29/R31).
    const double cp[4] = {15e-9, 220e-9, 470e-12, 4.7e-9};
    int p = node();
    addAllPass(path, c3, e3, p, cp[0], parts, 0);
    for (int k = 1; k <= 3; ++k) {
        if (k == 2) {  // the second circuit (the model's header)
            addInputCopy(*dk, vcc, p);
            p = path.split(p);
            dk = &path.dk();
            vcc = path.vcc();
        }
        const int b = node(), c = node(), e = node();
        dk->addResistor(vcc, b, 100e3);    // R14, R20, R26
        dk->addResistor(b, gnd, 47e3);     // R12, R21, R24
        dk->addResistor(p, b, 100e3);      // R13, R19, R25
        dk->addCapacitor(b, e, 1e-6);      // C7, C10, C13
        addDarlington(*dk, vcc, c, p, e);  // Q4/Q5, Q6/Q7, Q8/Q9
        dk->addResistor(vcc, c, 4.7e3);    // R18, R22, R29
        dk->addResistor(e, gnd, 4.7e3);    // R17, R23, R31
        if (k == 1) path.addProbe("Q5 C", c);
        const int next = node();
        addAllPass(path, c, e, next, cp[k], parts, k);
        p = next;
    }

    // Q10: a follower biased (R30/R33 through R32) and bootstrapped (C16) as the stages are
    const int b10 = node(), e10 = node();
    dk->addResistor(vcc, b10, 68e3);     // R30
    dk->addResistor(b10, gnd, 47e3);     // R33
    dk->addResistor(p, b10, 100e3);      // R32
    dk->addCapacitor(b10, e10, 1e-6);    // C16
    dk->addNpn(vcc, p, e10, npn::N2N3904);  // Q10
    dk->addResistor(e10, gnd, 22e3);     // R34
    path.addProbe("Q10 E", e10);

    const int w = node();
    dk->addCapacitor(e10, w, 1e-6);      // C17
    const int out = addMixer(path, w, path.carry(0, e3));
    path.returnFrom(0, w);
    path.setOutput(out);
}

// The LFO: the Darlington Q11/Q12 biased by R39/R41 through R40, its emitter (R46) back to its
// base through C19, C20, C21, whose middle nodes the emitter feeds through two legs: R44 and
// R45 220k, each across R42 or R43 and a track of SPEED. D1/D2 across C20 limit the swing. The
// kick in series with C21 (LfoCircuit::kick).
// The lamp driver: INTENSITY (from C22, the emitter's swing) into Q13's base through C23 and
// R49, biased by R47 from its collector; R48 and TR1 in its emitter, the lamp in its
// collector, from the supply.
LfoCircuit buildLfo(DKCircuit& dk, int vcc, const PartValues& parts) {
    auto node = [&dk] { return dk.addNode(); };
    const int vl = node(), b = node(), o = node(), n1 = node(), n2 = node(), nk = node();
    const int s1 = node(), s2 = node();
    dk.addResistor(vcc, vl, 3.3e3);      // R39
    dk.addResistor(vl, gnd, 4.7e3);      // R41
    dk.addResistor(vl, b, 2.2e6);        // R40
    addDarlington(dk, vcc, vcc, b, o);  // Q11/Q12
    dk.addResistor(o, gnd, 4.7e3);       // R46
    dk.addCapacitor(b, n1, 1e-6);        // C19
    dk.addCapacitor(n1, n2, 1e-6);       // C20
    dk.addDiodePair(n1, n2, diode::D1N914);  // D1, D2
    dk.addCapacitor(n2, nk, 1e-6);       // C21
    const int kick = dk.addVoltageSource(nk, gnd);
    dk.addResistor(o, n1, 220e3);        // R44
    dk.addResistor(n1, s1, parts[kLegs]);  // R42
    dk.addResistor(o, n2, 220e3);        // R45
    dk.addResistor(n2, s2, parts[kLegs]);  // R43
    // SPEED, 100k dual: each track from R42 (R43) to the emitter, its wiper there too
    const Pot speed = addDualRheostat(dk, s1, o, s2, o, 100e3);

    const int dp = node(), dw = node(), h = node(), b13 = node(), c13 = node(), e13 = node(), t1 = node();
    dk.addCapacitor(o, dp, 10e-6);       // C22
    const Pot depth = addPot(dk, dp, dw, gnd, 50e3);  // INTENSITY
    dk.addCapacitor(dw, h, 10e-6);       // C23
    dk.addResistor(h, b13, 4.7e3);       // R49
    dk.addResistor(c13, b13, 100e3);     // R47
    // R50 open (the model's header)
    dk.addNpn(c13, b13, e13, npn::N2N3904);  // Q13
    dk.addResistor(e13, t1, 68.0);       // R48
    dk.addResistor(t1, gnd, parts[kTrim] + 1.0);  // TR1
    const LampParams lamp{.volts = 28.0, .amps = parts[kLampAmps] * 1e-3, .kelvin = 2400.0, .tau = parts[kLampTau] * 1e-3};
    const int filament = dk.addConductance(vcc, c13, lamp.amps / lamp.volts);
    return {.knobs = {speed, depth},
            .kick = kick,
            .lamp = filament,
            .lampParams = lamp,
            .probes = {{{"Q12 E", o}, {"Q13 C", c13}}}};
}

}  // namespace

const PhaseModel univibe{
    .id = "univibe",
    .name = "Uni-Vibe",
    .vcc = kVcc,
    // SPEED: rotation 1 fully clockwise, both tracks shorted (reverse log, as Keen advises for
    // a panel knob; the original's foot pedal turned a log pot the other way). INTENSITY linear.
    .knobs = {{{.name = "Speed", .ohms = 100e3, .taper = kReverseAudio, .rotation = 0.5},
               {.name = "Intensity", .ohms = 50e3, .taper = kLinear, .rotation = 0.7}}},
    .modes = {"CHORUS", "VIBRATO"},
    .levelTrimDb = 1.5,  // phasetool loudness: a plucked riff, K-weighted, against the Phase 90's two modes
    .lfoVcc = kLfoVcc,
    .build = build,
    .buildLfo = buildLfo,
    .parts = {{{.name = "TR1 lamp idle trim", .value = 0.0, .min = 0.0, .max = 200.0, .unit = "ohm"},
               {.name = "Lamp rating at 28 V", .value = 40.0, .min = 20.0, .max = 80.0, .unit = "mA"},
               {.name = "R42/R43 speed legs", .value = 2.2e3, .min = 1e3, .max = 4.7e3, .unit = "ohm"},
               {.name = "Lamp time constant", .value = 20.0, .min = 5.0, .max = 100.0, .unit = "ms"},
               {.name = "LDR1 in the lamp's full light", .value = 5.26e3, .min = 500.0, .max = 50e3, .unit = "ohm"},
               {.name = "LDR rise time", .value = 47.0, .min = 5.0, .max = 200.0, .unit = "ms"}}},
};

}  // namespace phase::models
