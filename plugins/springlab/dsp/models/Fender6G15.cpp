// Fender Reverb Unit 6G15 (1961): the standalone tube spring reverb. A 12AT7 amplifies the
// guitar twice, DWELL between its halves; a 6K6GT drives the pan through a transformer; half a
// 7025 recovers the springs' signal, which TONE and a 250 pF capacitor thin out; the other half, a
// cathode follower, carries the dry guitar; and MIXER, a pot between the two, pans from one to
// the other.
//
// SPICE reference: reference/spice/reverb6g15.lib (same names), which gives the sources. Fender
// drew no designators: the parts are named by where they sit.
#include "Models.h"

namespace reverb::models {

namespace {

// Part values the Guts panel may change (ReverbModel::parts), in this order.
enum { kLeakage, kMagnetizing, kDriveCap, kWetCap };

// The driver transformer, Fender 125A12A: 30.15 turns to 1 as measured on an original; its
// resistances and inductances are those of its replacement, Hammond's 1750AX.
constexpr double kTurns = 30.15, kPrimaryOhms = 345.0, kSecondaryOhms = 0.7;

ReverbCircuit build(DKCircuit& dk, int in, int b1, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };

    // the supply: B1 (295 V) feeds the 6K6GT; 10k and 40 uF make B2 for the four triodes
    const int b2 = node();
    dk.addResistor(b1, b2, 10e3);
    dk.addCapacitor(b2, gnd, 40e-6);

    // V1A, half the 12AT7: the input stage, its plate load tapped a tenth up from the supply
    const int p1a = node(), k1a = node(), tap = node(), dw = node();
    dk.addResistor(in, gnd, 1e6);
    addTriode(dk, p1a, in, k1a, tube::T12AT7);
    dk.addResistor(k1a, gnd, 1.5e3);
    dk.addCapacitor(k1a, gnd, 25e-6);
    dk.addResistor(p1a, tap, 100e3);
    dk.addResistor(tap, b2, 10e3);
    dk.addCapacitor(tap, dw, 10e-9);

    // DWELL, then V1B, the other half
    const int g1b = node(), p1b = node(), k1b = node(), g2 = node();
    const Pot dwell = addPot(dk, dw, g1b, gnd, 250e3);
    addTriode(dk, p1b, g1b, k1b, tube::T12AT7);
    dk.addResistor(k1b, gnd, 1.5e3);
    dk.addResistor(p1b, b2, 100e3);
    dk.addCapacitor(p1b, g2, parts[kDriveCap] * 1e-9);
    dk.addResistor(g2, gnd, 220e3);

    // V2, the 6K6GT, its screen on B1, and the transformer to the pan
    const int p2 = node(), k2 = node(), pa = node(), pb = node(), sec = node(), send = node();
    addPentode(dk, p2, b1, g2, k2, tube::T6K6GT);
    dk.addResistor(k2, gnd, 1e3);
    dk.addCapacitor(k2, gnd, 25e-6);
    dk.addResistor(p2, pa, kPrimaryOhms);
    dk.addInductor(pa, pb, parts[kLeakage]);
    dk.addInductor(pb, b1, parts[kMagnetizing]);
    dk.addTransformer(pb, b1, sec, gnd, 1.0 / kTurns);
    dk.addResistor(sec, send, kSecondaryOhms);

    // V3A, half the 7025: the recovery stage, its grid on the pan's output coil alone
    const int ret = node(), p3a = node(), k3a = node(), tn3 = node(), tnw = node(), tn1 = node(), wet = node();
    addTriode(dk, p3a, ret, k3a, tube::T12AX7);
    dk.addResistor(k3a, gnd, 1.5e3);
    dk.addCapacitor(k3a, gnd, 250e-6);
    dk.addResistor(p3a, b2, 100e3);
    dk.addCapacitor(p3a, tn3, 0.1e-6);
    const Pot tone = addPot(dk, tn3, tnw, tn1, 50e3);  // lug 3 the springs' signal, lug 1 the cap to ground
    dk.addCapacitor(tn1, gnd, 10e-9);
    dk.addCapacitor(tnw, wet, parts[kWetCap] * 1e-12);

    // V3B, the other half: the dry guitar's cathode follower
    const int g3b = node(), k3b = node(), dry = node(), out = node();
    dk.addCapacitor(in, g3b, 50e-9);
    dk.addResistor(b2, g3b, 2.2e6);
    dk.addResistor(g3b, gnd, 2.2e6);
    addTriode(dk, b2, g3b, k3b, tube::T12AX7);
    dk.addResistor(k3b, gnd, 100e3);
    dk.addCapacitor(k3b, dry, 0.1e-6);

    // MIXER: from the dry signal to the springs'
    const Pot mixer = addPot(dk, wet, out, dry, 250e3);

    ReverbCircuit c{.out = out, .send = send, .ret = ret};
    c.knobs[kDwell] = dwell;
    c.knobs[kMix] = mixer;
    c.knobs[kTone] = tone;
    c.probes = {{{"V1A plate", p1a}, {"V1B plate", p1b}, {"6K6 cathode", k2}, {"6K6 plate", p2}, {"V3A plate", p3a},
                 {"B2", b2}}};
    return c;
}

}  // namespace

const ReverbModel reverb6g15{
    .id = "reverb6g15",
    .name = "Surf 61",
    .vcc = 295.0,
    .knobs = {{{.name = "Dwell", .ohms = 250e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Mixer", .ohms = 250e3, .taper = kLinear, .rotation = 0.5},
               {.name = "Tone", .ohms = 50e3, .taper = kLinear, .rotation = 0.5}}},
    .input = coil::inputA,
    .output = coil::outputB,
    .build = build,
    .parts = {{{.key = "tr_leakage", .name = "Transformer leakage", .value = 0.423, .min = 0.05, .max = 1.0, .unit = "H"},
               {.key = "tr_primary", .name = "Transformer primary", .value = 6.0, .min = 2.0, .max = 20.0, .unit = "H"},
               {.key = "c_drive", .name = "Driver coupling cap", .value = 2.0, .min = 1.0, .max = 10.0, .unit = "nF"},
               {.key = "c_wet", .name = "Wet coupling cap", .value = 250.0, .min = 100.0, .max = 1000.0, .unit = "pF"}}},
};

}  // namespace reverb::models
