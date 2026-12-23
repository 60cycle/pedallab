// Diamond Compressor (CPR-1, 2005): 100k and a vactrol's photocell to ground divide the signal, an
// op-amp (IC1A) amplifies what is left 3 to 33 times (COMPRESSION), and two switches (Q5, Q6), one
// on each half of its swing, pull C20 down at the peaks beyond a B-E drop: C20 lights the vactrol's
// LED through R24. Louder, more light, less signal. Then the EQ, a tilt about 900 Hz (Quad's),
// whose amplifier turns the signal upside down, as the pedal does.
//
// COMPRESSION is the gain before the detector, so it raises quiet notes and leaves loud ones at
// the detector's threshold. The attack is Q5 and Q6 on C20 and the cell lighting up; the release
// is the cell's, whose traps let go slowly.
//
// Circuit, values and designators: Aion FX's Quartz documentation (v1.1.0, the guitar version),
// which agrees with madbean's Rough Cut and WhiteKeyHole's trace. Left out: the Quartz's additions
// (the frequency and defeat switches, the hi-cut), the 820p across each coupling capacitor (which
// its documentation mentions), the LED that shows the compression, the supply's diode and filter
// (an ideal 9 V). Op-amps as the labs' (core/dsp/OpAmp.h); the LM358 swings to ground.
//
// The VTL5C3: PerkinElmer's data sheet (VactrolParams fitted to its curves: see kVactrol).
//
// SPICE reference: reference/spice/diamond.lib (same designators).
#include "Models.h"
#include "OpAmp.h"

namespace comp::models {

namespace {

constexpr double kVcc = 9.0;
// The LM358's output: from about ground to 1.5 V below the supply.
constexpr ClampParams kLm358{.vHigh = kVcc - 2.1, .vLow = 0.65};
// The vactrols' LED (one input curve for the family): 1 mA at 1.46 V, 10 mA at 1.55 V.
constexpr DiodeParams kLed{.Is = 5.9e-20, .N = 1.511};

// The VTL5C3's cell (VactrolCell), fitted to the data sheet's typical curves: resistance against
// current (curve 2: used to light, as its response tests) and turn-on and turn-off at 10 and 40 mA.
// The turn-offs, the pedal's release, are within x1.13 rms, 1k to 1M; the settled resistance
// within x1.4 from 0.3 to 40 mA, the turn-ons x1.5 (faster than the sheet below 1 ms).
constexpr VactrolParams kVactrol{.m = 1.195, .tau = 4.33e-3, .beta = 1.562e5, .darkOhms = 10e6,
                                 .trapRate = 5255.0, .trapFill = 8.4e-5, .trapHold = 8.11e-3};

// The input buffer (Q1 on the current source Q2) is in full but for D2 and D3, which hold Q2's base
// at a voltage: a resistor under R3 that gives the same one (ohms). The EQ's buffer (Q3 on Q4)
// follows IC1A, whose swing never takes it out of its straight range: gain 1 and its output
// resistance, Vt over its 1.2 mA. The SPICE reference has both in full.
constexpr double kD2D3 = 3198, kQ3Ohms = 22.0;

constexpr double kR5 = 100e3, kR24 = 3.32e3;
constexpr double kR7 = 475e3;  // what loads the divider besides the cell

// Part values the Guts panel may change (CompModel::parts), in this order.
enum { kCellOhms, kC20, kR24Part, kC6 };

CompCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const int vb = node();
    dk.addResistor(vcc, vb, 10e3);    // R31
    dk.addResistor(vb, gnd, 10e3);    // R32
    dk.addCapacitor(vb, gnd, 47e-6);  // C25

    // the input buffer
    const int i1 = node(), b1 = node(), e1 = node(), b2 = node(), e2 = node();
    dk.addResistor(in, gnd, 1e6);         // RPD
    dk.addCapacitor(in, gnd, 100e-12);    // C1
    dk.addCapacitor(in, i1, 100e-9);      // C2
    dk.addResistor(i1, vb, 475e3);        // R1
    dk.addResistor(i1, b1, 100.0);        // R2
    dk.addNpn(vcc, b1, e1, npn::MPSA18);  // Q1
    dk.addNpn(e1, b2, e2, npn::N2N5088);  // Q2, a current source
    dk.addResistor(vcc, b2, 22.1e3);      // R3
    dk.addResistor(b2, gnd, kD2D3);
    dk.addResistor(e2, gnd, 475.0);       // R4
    dk.addResistor(e1, gnd, 1e9);  // its DC path: only junctions else

    // the divider: R5 against the cell
    const int c3 = node(), x = node(), c4 = node(), p = node();
    dk.addCapacitor(e1, c3, 330e-9);  // C3
    dk.addResistor(c3, x, kR5);       // R5
    const int cell = dk.addConductance(x, gnd, 1.0 / kR5);
    dk.addCapacitor(x, c4, 100e-9);   // C4
    dk.addResistor(c4, p, 1e3);       // R6
    dk.addResistor(p, vb, kR7);       // R7

    // the amplifier
    const int m = node(), o = node(), r9 = node(), r8 = node();
    addOpAmp(dk, p, m, o, opAmpSwing(kVcc));       // IC1A
    dk.addResistor(m, r9, 3.32e3);                 // R9
    dk.addCapacitor(r9, gnd, parts[kC6] * 1e-6);   // C6
    dk.addCapacitor(o, m, 100e-12);                // C5
    dk.addResistor(o, r8, 6.81e3);                 // R8
    const Pot compression = addRheostat(dk, r8, m, 100e3);

    // the detector: Q5 on the signal's peaks, Q6 on its troughs
    const int a = node(), oa = node(), ba = node(), k = node();
    dk.addCapacitor(o, a, 3.3e-9);         // C17
    dk.addResistor(a, vb, 475e3);          // R20
    addOpAmp(dk, a, oa, oa, kLm358);       // IC2A
    dk.addCapacitor(oa, ba, 10e-9);        // C19
    dk.addResistor(ba, gnd, 221e3);        // R23
    dk.addDiode(gnd, ba, diode::D1N914);   // D6
    dk.addNpn(k, ba, gnd, npn::N2N4401);   // Q5
    const int r25 = node(), n = node(), q = node(), ob = node(), bb = node();
    dk.addResistor(o, r25, 100e3);         // R25
    dk.addCapacitor(r25, n, 15e-9);        // C21
    dk.addResistor(n, ob, 100e3);          // R27
    dk.addResistor(q, vb, 475e3);          // R26
    addOpAmp(dk, q, n, ob, kLm358);        // IC2B
    dk.addCapacitor(ob, bb, 10e-9);        // C22
    dk.addResistor(bb, gnd, 221e3);        // R28
    dk.addDiode(gnd, bb, diode::D1N914);   // D7
    dk.addNpn(k, bb, gnd, npn::N2N4401);   // Q6
    const int led = node();
    dk.addCapacitor(k, gnd, parts[kC20] * 1e-6);  // C20
    dk.addResistor(k, gnd, 1e9);  // the branch's DC path, only junctions else
    dk.addDiode(vcc, led, kLed);
    dk.addResistor(led, k, parts[kR24Part]);      // R24

    // the EQ, behind its own buffer
    const int e3o = node(), e3 = node();
    dk.addVcvs(e3o, gnd, o, gnd, 1.0);  // Q3
    dk.addResistor(e3o, e3, kQ3Ohms);
    const int t = node(), lo = node(), hi = node(), w = node(), v = node(), c10 = node(), c13 = node(), pb = node();
    dk.addCapacitor(e3, t, 330e-9);   // C9
    dk.addResistor(t, lo, 47.5e3);    // R15
    dk.addResistor(hi, v, 47.5e3);    // R16
    dk.addResistor(t, v, 95.3e3);     // R14
    dk.addCapacitor(t, c10, 5.6e-9);  // C10
    dk.addResistor(c10, hi, 15e3);    // R17
    dk.addCapacitor(v, c13, 5.6e-9);  // C13
    dk.addResistor(c13, lo, 15e3);    // R18
    const Pot eq = addPot(dk, hi, w, lo, 50e3);
    dk.addCapacitor(w, v, 100e-12);   // C16
    dk.addResistor(pb, vb, 475e3);    // R19
    addOpAmp(dk, pb, w, v, opAmpSwing(kVcc));  // IC1B

    const int c7 = node(), top = node(), out = node();
    dk.addCapacitor(v, c7, 100e-9);   // C7
    dk.addResistor(c7, top, 10e3);    // R10
    const Pot volume = addPot(dk, top, out, gnd, 100e3);

    VactrolParams vactrol = kVactrol;
    vactrol.sens = vactrol.sensFor(parts[kCellOhms]);
    return {.out = out,
            .control = led,
            .controlRef = k,
            .optical = {.cell = cell, .ohms = parts[kR24Part], .params = vactrol},
            .knobs = {volume, compression, eq},
            .probes = {{{"Q1 E", e1}, {"IC1 1", o}, {"IC1 7", v}, {"C20", k}}}};
}

// R5 against the cell and R7.
double gain(double cell, const PartValues&) { return 1.0 / (1.0 + kR5 * (cell + 1.0 / kR7)); }

}  // namespace

const CompModel diamond{
    .id = "diamond",
    .name = "Diamond",
    .vcc = kVcc,
    .knobs = {{{.name = "Volume", .ohms = 100e3, .taper = kAudio, .rotation = 0.5},
               {.name = "Compression", .ohms = 100e3, .taper = kLinear, .rotation = 0.6},
               {.name = "EQ", .ohms = 50e3, .taper = kLinear, .rotation = 0.5}}},
    .levelTrimDb = 8.9,
    .build = build,
    .gain = gain,
    .parts = {{{.key = "vtl5c3_at_1_ma", .name = "VTL5C3 at 1 mA", .value = 45e3, .min = 10e3, .max = 200e3,
                .unit = "ohm"},
               {.key = "c20_detector", .name = "C20 detector", .value = 2.2, .min = 0.47, .max = 47.0, .unit = "uF"},
               {.key = "r24_led", .name = "R24 LED", .value = kR24, .min = 1e3, .max = 22e3, .unit = "ohm"},
               {.key = "c6_low_end", .name = "C6 low end", .value = 1.0, .min = 0.1, .max = 4.7, .unit = "uF"}}},
};

}  // namespace comp::models
