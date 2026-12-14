// Morley Bad Horsie 2 (VAI-2), electro-optical: a Cry Baby-style core with two 2N3904s
// whose pot is an LDR, between TL074 buffers. Two models, one per position of the mode
// switch SW1: normal, and Contour (the wah through U2B, a second resonant peak that the
// CONTOUR knob P1 moves; its WAH LEVEL knob P2 is fixed at minimum, the plugin's output
// level does the same). The wah is engaged: the optical on/off detector and the LEDs are
// left out, the JFET switch is reduced to F1's on-resistance.
//
// SPICE reference: reference/spice/badhorsie2.lib (same designators, same op-amp macros).
#include "Models.h"
#include "Transistors.h"

namespace wah::models {

namespace {

constexpr double kVcc = 9.0;
// LDR2 range: an ASSUMPTION (the print gives no value), as LdrMin/LdrMax in the SPICE file.
constexpr double kLdrMin = 1e3, kLdrMax = 1e6;
// Part values the Guts panel may change (WahModel::parts), in this order.
enum { kRL, kLdrLo, kLdrHi };
constexpr std::array<PartSpec, kMaxParts> kParts{{
    {.name = "L1 loss", .value = 67.0, .min = 12.0, .max = 400.0, .unit = "ohm"},  // 12 ohm copper + core
    {.name = "LDR min (toe)", .value = kLdrMin, .min = 100.0, .max = 20e3, .unit = "ohm"},
    {.name = "LDR max (heel)", .value = kLdrMax, .min = 50e3, .max = 20e6, .unit = "ohm"},
}};
// LDR2 exponential in pedal travel between its ends (see the models below).
double ldrTaper(const PartValues& v) { return std::max(1.0001, v[kLdrHi] / v[kLdrLo]); }
// TL074 output clamp: diodes to vcc - 2 V and to 2 V (V- is ground).
constexpr ClampParams kClamp{.vHigh = kVcc - 2.0, .vLow = 2.0, .Is = 1e-14};

// TL074 unity-gain follower (SPICE tl07xbuf): input copied to the clamp through 1k.
void addFollower(DKCircuit& dk, int inp, int out) {
    const int gnd = DKCircuit::ground;
    const int a = dk.addNode(), b = dk.addNode(), o = dk.addNode();
    dk.addVcvs(a, gnd, inp, gnd, 1.0);  // E1
    dk.addResistor(a, b, 1e3);          // R1
    dk.addClamp(b, kClamp);             // Dhi, Dlo
    dk.addVcvs(o, gnd, b, gnd, 1.0);    // E2
    dk.addResistor(o, out, 50);         // Rout
}

// TL074 section with its own feedback (SPICE tl07x): gain 10k into the clamp through 10k.
void addOpAmp(DKCircuit& dk, int inp, int inn, int out) {
    const int gnd = DKCircuit::ground;
    const int a = dk.addNode(), b = dk.addNode(), o = dk.addNode();
    dk.addVcvs(a, gnd, inp, inn, 10e3);   // E1
    dk.addResistor(a, b, 10e3);           // R1
    dk.addClamp(b, kClamp);               // Dhi, Dlo
    dk.addVcvs(o, gnd, b, gnd, 1.0);      // E2
    dk.addResistor(o, out, 50);           // Rout
}

constexpr double kContourOhms = 50e3;  // P1 B50K CONTOUR

CoreCircuit build(DKCircuit& dk, int in, int vcc, const PartValues& parts, bool contour) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };
    const int v2 = node(), n5 = node(), inb = node(), buf = node();
    const int n12 = node(), b3 = node(), c3 = node(), e3 = node(), vf = node();
    const int na = node(), nl = node(), nm = node(), nb = node(), wah = node();
    const int nldr = node(), nrh = node(), b4 = node(), c4 = node(), e4 = node();
    const int n35 = node(), n36 = node(), inp = node(), inn = node(), cout = node();
    const int n22 = node(), np1 = node(), np1w = node(), np2 = node(), clev = node(), np2b = node();
    const int n14 = node(), ina = node(), bufa = node(), wet = node(), mix = node();
    const int nac = node(), ind = node(), bufd = node(), n17 = node(), out = node();

    // V/2 reference
    dk.addResistor(vcc, v2, 10e3);      // R25
    dk.addResistor(v2, gnd, 10e3);      // R26
    dk.addCapacitor(v2, gnd, 1e-6);     // C13
    // input buffer U2C
    dk.addCapacitor(in, n5, 10e-9);     // C5
    dk.addResistor(n5, inb, 1e3);       // R10
    dk.addResistor(inb, v2, 1e6);       // R11 bias
    addFollower(dk, inb, buf);          // U2C
    // wah core
    dk.addResistor(buf, n12, 68e3);     // R12 input resistor
    dk.addCapacitor(n12, b3, 10e-9);    // C7  input coupling
    dk.addNpn(c3, b3, e3, npn::N2N3904);  // T3 gain stage
    dk.addResistor(e3, gnd, 220);       // R20
    dk.addResistor(vcc, vf, 1.5e3);     // R18 supply filter for the core
    dk.addResistor(vf, c3, 22e3);       // R19 collector load
    dk.addResistor(b3, na, 1.5e3);      // R13 base to the tank
    dk.addResistor(na, nl, 47);         // R16
    dk.addResistor(nl, nm, parts[kRL]); // L1  losses: 12 ohm copper (printed) + core, estimated
    const int tank = dk.addInductor(nm, nb, 0.5, true);  // L1  500 mH
    dk.addResistor(na, nb, 33e3);       // R15 sets Q (across L1)
    dk.addCapacitor(nb, gnd, 4.7e-6);   // C8
    dk.addResistor(nb, gnd, 100e3);     // R14
    dk.addResistor(nb, c3, 470e3);      // R17 DC feedback bias
    dk.addCapacitor(c3, wah, 0.22e-6);  // C10 output coupling
    dk.addResistor(wah, nldr, 100e3);   // R24 in series with LDR2
    // LDR2 = min + t * (max - min): fixed part plus a rheostat (Wah adds 1 ohm).
    const double ldrLo = parts[kLdrLo], ldrHi = std::max(parts[kLdrHi], ldrLo + 1.0);
    dk.addResistor(nldr, nrh, ldrLo - 1.0);
    const Pot pot = addRheostat(dk, nrh, gnd, ldrHi - ldrLo);  // LDR2
    dk.addCapacitor(b4, nldr, 0.22e-6); // C11
    dk.addResistor(b4, c3, 470e3);      // R21 T4 bias from T3 collector
    dk.addNpn(c4, b4, e4, npn::N2N3904);  // T4 feedback emitter follower
    dk.addResistor(vf, c4, 1e3);        // R22
    dk.addResistor(e4, gnd, 10e3);      // R23
    dk.addCapacitor(e4, na, 10e-9);     // C9  feedback into the tank
    // contour stage U2B: off the signal path in normal mode, but it loads the wah output
    dk.addResistor(wah, n35, 100e3);    // R35
    dk.addResistor(n35, n36, 82e3);     // R36
    dk.addCapacitor(n35, n36, 1e-9);    // C19
    dk.addCapacitor(n36, inn, 4.7e-9);  // C20
    dk.addResistor(vcc, inp, 1e6);      // R37
    dk.addResistor(inp, gnd, 1.2e6);    // R38
    dk.addCapacitor(inp, gnd, 1e-6);    // C21
    addOpAmp(dk, inp, inn, cout);       // U2B
    dk.addCapacitor(inn, n22, 5e-12);   // C22 (drawn in series with R39)
    dk.addResistor(n22, cout, 1.2e6);   // R39
    dk.addResistor(inn, cout, 470e3);   // R40
    dk.addCapacitor(inn, np1, 2.2e-9);  // C23
    dk.addCapacitor(np1, cout, 2.2e-9); // C24
    Pot knob;
    if (contour)  // P1 B50K CONTOUR, a rheostat (its wiper is tied to the R41 end): the knob
        knob = addRheostat(dk, np1, np1w, kContourOhms);
    else          // off the signal path in normal mode: at mid, as in the SPICE file
        dk.addResistor(np1, np1w, kContourOhms / 2 + 1);
    dk.addResistor(np1w, gnd, 1e3);     // R41
    dk.addCapacitor(cout, np2, 1e-6);   // C25
    // P2 B100K CONTOUR LEVEL: at minimum (wiper at the R42 end) in Contour mode, at mid in normal
    dk.addResistor(np2, clev, contour ? 100e3 + 1 : 50e3 + 1);  // P2, pin 1 to wiper
    dk.addResistor(clev, np2b, contour ? 1 : 50e3 + 1);         // P2, wiper to pin 3
    dk.addResistor(np2b, gnd, 68e3);    // R42
    // SW1A: the wet buffer takes the wah output (NORMAL, W2-W3) or P2's wiper (CONTOUR, W2-W1)
    const int sw = contour ? clev : wah;
    dk.addCapacitor(sw, n14, 10e-9);    // C14
    dk.addResistor(n14, ina, 1e3);      // R27
    dk.addResistor(ina, v2, 1e6);       // R28 bias
    addFollower(dk, ina, bufa);         // U2A
    dk.addCapacitor(bufa, wet, 30e-9);  // C15
    dk.addResistor(wet, v2, 470e3);     // R29
    dk.addResistor(wet, mix, 219);      // F1 on-resistance (F2 off)
    // output buffer U2D
    dk.addResistor(mix, v2, 470e3);     // R30
    dk.addCapacitor(mix, nac, 47e-9);   // C16
    dk.addResistor(nac, v2, 470e3);     // R31
    dk.addResistor(nac, ind, 1e3);      // R33
    addFollower(dk, ind, bufd);         // U2D
    dk.addCapacitor(bufd, n17, 100e-9); // C17
    dk.addResistor(n17, out, 10e3);     // R34
    CoreCircuit core{out, pot, tank, na, nb};
    core.knob = knob;
    core.potOhms = ldrHi - ldrLo;
    return core;
}

CoreCircuit buildNormal(DKCircuit& dk, int in, int vcc, const PartValues& p) { return build(dk, in, vcc, p, false); }
CoreCircuit buildContour(DKCircuit& dk, int in, int vcc, const PartValues& p) { return build(dk, in, vcc, p, true); }

}  // namespace

const WahModel badhorsie2{
    .id = "badhorsie2",
    .name = "Wild Horso",
    .vcc = kVcc,
    .potOhms = kLdrMax - kLdrMin,
    .qOhms = 33e3,  // R15, across the tank (Q control)
    .levelTrimDb = +1.1,
    // ESTIMATE: LDR2 exponential in pedal travel, from kLdrMax heel down to kLdrMin toe
    // down (t = (1000^r - 1) / 999 makes LDR2 = 1k * 1000^r). Real LDR and shutter unknown.
    .taperBase = kLdrMax / kLdrMin,
    .heelRotation = 1.0,
    .toeRotation = 0.0,
    // reference/out/badhorsie2/metrics.csv, line source.
    .peakHz = {1607, 1517, 1400, 1247, 1099, 946, 815, 702, 604, 532, 480, 438, 413, 394, 381, 372},
    .build = buildNormal,
    .parts = kParts,
    .taperFor = ldrTaper,
};

const WahModel badhorsie2contour{
    .id = "badhorsie2contour",
    .name = "Wild Horso Contour",
    .vcc = kVcc,
    .potOhms = kLdrMax - kLdrMin,
    .qOhms = 33e3,  // R15, across the tank (Q control)
    .levelTrimDb = +0.9,  // CONTOUR at its default
    .taperBase = kLdrMax / kLdrMin,  // as the normal mode
    .heelRotation = 1.0,
    .toeRotation = 0.0,
    // The wah's own resonance, which the pedal moves: the normal mode's table. The response's
    // overall maximum is not used: at some pedal positions it is the fixed Contour peak, which
    // would make the table non-monotonic (reference/out/badhorsie2contour/metrics.csv).
    .peakHz = {1607, 1517, 1400, 1247, 1099, 946, 815, 702, 604, 532, 480, 438, 413, 394, 381, 372},
    .build = buildContour,
    .parts = kParts,
    .taperFor = ldrTaper,
    .resonanceModel = &badhorsie2,
    .knobName = "CONTOUR",
    .knobOhms = kContourOhms,
    .knobDefault = 0.5,
};

}  // namespace wah::models
