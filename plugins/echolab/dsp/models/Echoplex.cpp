// Maestro Echoplex EP-3, 1970: a loop of tape past a record head that slides and a play head that
// stands still, 60 to 600 ms apart. The guitar goes through one JFET, whose gain and treble colour it
// even with no echo. From there RECORD LEVEL, a trimmer inside, takes it to the recording amplifier,
// where the repeats join it through ECHO SUSTAIN. ECHO VOLUME is one pot with its wiper on ground:
// turned to one end it shorts the echo, to the other the guitar.
//
// Circuit, values and DC voltages: Norlin's "Maestro Echoplex Owner-Service Manual", the EP-3
// drawing for serial no. 12961 to 28591 (the one for 9451 to 12960 has the same audio path), with
// its supplement's correction: .022 uF across Q5's source resistor. The drawing has the .002 uF by
// RECORD LEVEL go round the whole trimmer, which then could not bring the echo down to where the manual
// has it set, by 14 dB, and would leave it no bass: here it goes round the 47k alone.
// ECHO SUSTAIN is the parts list's 500K audio pot, ECHO VOLUME its linear one: the manual has the
// repeats hold themselves at 6 to 8 on the first. The transistors have no published cards: the TIS98s'
// current gain is what the drawing's voltages need, and so is the TIS58's pinch-off with an Idss in
// the middle of its data sheet's 2.5 to 8 mA.
//
// The tape (core/dsp/Tape.h): the play head is a Nortronics G1H2K and the record head an H4R (the
// manual's G1HT2K and A1HC44R, by their resistance too). Nortronics measured both at 7.5 ips on 3M 190
// tape (Magnetic Tape Head Specifications): the current in, the volts out, how far under saturation
// that is and what is left at 10 kHz. The speed, about 8 ips: Arnardottir, Abel and Smith, "A Digital
// Model of the Echoplex Tape Delay" (AES 125, 2008). Wow and flutter: Maestro allows the EP-3
// 0.3 %, here at the pressure roller's 3.5 Hz and the capstan's 22, what stands out in a real one's.
//
// Two of EchoLab's knobs are not on the machine's panel: GAIN is its RECORD LEVEL trimmer, at 5 as the
// manual sets it (echo alone as loud as the guitar alone at 1 kHz and -20 dB), and DEPTH how unevenly
// its transport runs, at 5 as much as Maestro allows.
//
// Left out: the bias oscillator and what the bias trap lets through of it, the erase head (the tape comes
// round clean), sound-on-sound, the supply's ripple.
//
// SPICE reference: reference/spice/echoplex.lib (the drawing has no designators but the transistors').
#include <algorithm>
#include <cmath>

#include "Models.h"

namespace echo::models {

namespace {

constexpr double kV = 22.0;  // D1, the zener
constexpr NpnParams kTis98{.Is = 10e-15, .Bf = 165.0, .Br = 4.0, .Vaf = 100.0, .Ise = 0.0};
constexpr double kIdss = 4e-3;  // the TIS58's (A)
constexpr double kHeadOhms = 70.0;  // the record head's winding
constexpr double kInch = 0.0254;

// Part values the Guts panel may change (EchoModel::parts), in this order.
enum { kPinchOff, kSpeed, kSpacing, kHeadroom };

void build(EchoPath& path, const PartValues& parts) {
    const auto node = [&path] { return path.dk().addNode(); };

    // Circuit 0: the play head and its amplifier, Q1 and Q2. The feedback that shapes the treble (18k and
    // .003) holds Q2's collector so well that what hangs on it is only its load here.
    int played = -1;
    {
        DKCircuit& dk = path.dk();
        TapeParams tape;
        tape.speed = parts[kSpeed] * kInch;
        tape.spacing = parts[kSpacing] * 1e-6;
        tape.headroom = std::pow(10.0, parts[kHeadroom] / 20.0);
        const int v = path.supply(kV), coil = path.fromTape(0, tape);
        const int h = node(), hot = node(), b1 = node(), v1 = node(), c1 = node(), e1 = node(), f = node(), e2 = node(), s = node(), load = node();
        played = node();
        dk.addInductor(coil, h, 800e-3);    // the echo head
        dk.addResistor(h, hot, 395.0);
        dk.addCapacitor(hot, b1, 1e-6);
        dk.addResistor(b1, e2, 470e3);
        dk.addResistor(v, v1, 10e3);
        dk.addCapacitor(v1, gnd, 35e-6);
        dk.addResistor(v1, c1, 22e3);
        dk.addNpn(c1, b1, e1, kTis98);      // Q1
        dk.addResistor(e1, f, 1e3);
        dk.addCapacitor(e1, f, 100e-6);
        dk.addResistor(f, gnd, 100.0);
        dk.addNpn(played, c1, e2, kTis98);  // Q2
        dk.addResistor(e2, gnd, 3.3e3);
        dk.addCapacitor(e2, gnd, 100e-6);
        dk.addResistor(v, played, 10e3);
        dk.addCapacitor(played, s, 3e-9);
        dk.addResistor(s, f, 18e3);
        dk.addCapacitor(played, load, 20e-9);   // circuit 1, as Q2 feels it
        dk.addResistor(load, gnd, 98e3);
        path.addProbe("Q1 collector", c1);
        path.addProbe("Q2 collector", played);
    }

    // Circuit 1: the guitar's JFET Q5, the two pots, the output, and Q3, where guitar and repeats meet.
    path.next();
    int mixed = -1;
    {
        DKCircuit& dk = path.dk();
        const int in = path.guitar();
        const int v = path.supply(kV), p = path.carry(0, played);
        const int a = node(), g = node(), v1 = node(), d = node(), s = node(), dry = node();
        dk.addCapacitor(in, a, 47e-9);
        dk.addResistor(a, g, 100e3);
        dk.addCapacitor(g, gnd, 100e-12);
        dk.addResistor(g, gnd, 1e6);
        dk.addResistor(v, v1, 1e3);
        dk.addCapacitor(v1, gnd, 35e-6);
        dk.addResistor(v1, d, 22e3);
        const double vto = parts[kPinchOff];
        dk.addNjf(d, g, s, {.Vto = vto, .Beta = kIdss / (vto * vto), .Lambda = 4e-3, .Is = 1e-14});  // Q5
        dk.addResistor(s, gnd, 3.3e3);
        dk.addCapacitor(s, gnd, 22e-9);     // missing on the drawing
        dk.addCapacitor(d, dry, 0.1e-6);
        path.setDry(g);
        path.addProbe("Q5 drain", d);

        const int wet = node(), back = node(), top = node(), low = node(), out = node();
        dk.addCapacitor(p, wet, 20e-9);
        dk.addResistor(wet, gnd, 220e3);    // the sound-on-sound pot
        path.setKnob(kRepeats, addPot(dk, wet, back, gnd, 500e3));  // ECHO SUSTAIN
        dk.addResistor(wet, top, 220e3);
        dk.addResistor(top, gnd, 100e3);    // on the ECHO OFF jack
        dk.addCapacitor(top, gnd, 470e-12);
        dk.addResistor(dry, low, 100e3);
        path.setKnob(kMix, addPot(dk, low, gnd, top, 500e3));       // ECHO VOLUME
        dk.addResistor(top, out, 100e3);
        dk.addResistor(low, out, 100e3);
        path.setOutput(out);

        const int w = node(), sum = node(), r = node(), b3 = node(), e3 = node();
        mixed = node();
        path.setKnob(kGain, addPot(dk, dry, w, gnd, 500e3));        // RECORD LEVEL
        dk.addResistor(w, sum, 47e3);
        dk.addCapacitor(w, sum, 2e-9);
        dk.addCapacitor(back, gnd, 100e-12);
        dk.addCapacitor(back, r, 1.5e-9);
        dk.addResistor(r, sum, 470e3);
        dk.addCapacitor(sum, b3, 0.1e-6);
        dk.addResistor(b3, gnd, 47e3);
        dk.addResistor(b3, mixed, 470e3);
        dk.addResistor(v1, mixed, 22e3);
        dk.addNpn(mixed, b3, e3, kTis98);   // Q3
        dk.addResistor(e3, gnd, 1e3);
        dk.addCapacitor(e3, gnd, 100e-6);
        path.addProbe("Q3 collector", mixed);
        // circuit 2, as Q3 feels it
        const int l1 = node(), l2 = node(), l3 = node();
        dk.addCapacitor(mixed, l1, 0.1e-6);
        dk.addResistor(l1, l2, 22e3);
        dk.addCapacitor(l1, l2, 2e-9);
        dk.addCapacitor(l2, l3, 0.33e-6);
        dk.addResistor(l3, gnd, 10e3);
        dk.addResistor(l2, gnd, 400e3);     // 4.7M and Q4's base
    }

    // Circuit 2: Q4, which lifts the treble and drives the record head.
    path.next();
    {
        DKCircuit& dk = path.dk();
        const int v = path.supply(kV), m = path.carry(1, mixed);
        const int l1 = node(), b = node(), l3 = node(), e = node(), x = node(), c = node(), t = node(), r = node();
        dk.addCapacitor(m, l1, 0.1e-6);
        dk.addResistor(l1, b, 22e3);
        dk.addCapacitor(l1, b, 2e-9);
        dk.addCapacitor(b, l3, 0.33e-6);
        dk.addResistor(l3, gnd, 10e3);
        dk.addResistor(v, b, 4.7e6);
        dk.addNpn(c, b, e, kTis98);         // Q4
        dk.addResistor(e, gnd, 2.2e3);
        dk.addCapacitor(e, x, 3e-9);
        dk.addInductor(x, gnd, 18e-3);
        dk.addResistor(x, gnd, 3.3e3);
        dk.addResistor(v, c, 10e3);
        dk.addCapacitor(c, t, 1e-6);
        dk.addInductor(t, r, 18e-3 + 50e-3);  // the bias trap's coil and the record head's
        dk.addResistor(r, gnd, kHeadOhms);
        path.toTape(0, r, kHeadOhms);
        path.addProbe("Q4 collector", c);
    }
}

// The slide: 60 to 600 ms at 8 ips.
double slide(double t, const PartValues& parts) { return 8.0 / parts[kSpeed] * (0.06 + 0.54 * t); }

double wear(double d) { return 2.0 * d; }

double fade(double t) { return std::min(1.0, 2.4 * t); }  // echotool repeats

}  // namespace

const EchoModel echoplex{
    .id = "echoplex",
    .name = "Tape 70",
    .knobs = {{{.name = "Echo delay", .taper = kLinear, .rotation = 0.5},
               {.name = "Echo sustain", .ohms = 500e3, .taper = kAudio, .rotation = 0.45},
               {.name = "Echo volume", .ohms = 500e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Record level", .ohms = 500e3, .taper = kAudio, .rotation = 0.5},
               {.name = "Wow", .taper = kLinear, .rotation = 0.3}}},
    .levelTrimDb = -8.8,
    .build = build,
    .slide = slide,
    .wear = wear,
    .fade = fade,
    .parts = {{{.key = "q5_vto", .name = "Q5 pinch-off", .value = -1.55, .min = -3.0, .max = -1.2, .unit = "V"},
               {.key = "tape_speed", .name = "Tape speed", .value = 8.0, .min = 6.0, .max = 10.0, .unit = "ips"},
               {.key = "spacing", .name = "Head to tape", .value = 5.22, .min = 2.0, .max = 15.0, .unit = "um"},
               {.key = "headroom", .name = "Tape headroom", .value = 0.0, .min = -9.0, .max = 9.0, .unit = "dB"}}},
};

}  // namespace echo::models
