// Fender Princeton Reverb AA1164 (1964), the reverb of a blackface amp, from the second stage on:
// the amp's second triode, where its volume control's wiper would be, feeds the dry signal on
// through 3.3M and the springs through 500 pF and a 12AT7, both halves in parallel, into a
// transformer; half a 12AX7 recovers them, REVERB sets how much joins the dry signal, and the
// other half amplifies the two together. There is no dwell: how hard the springs are driven
// follows the level into the unit (DRIVE).
//
// SPICE reference: reference/spice/princeton.lib (same names), which gives the sources. Fender
// drew no designators: the parts are named by where they sit.
#include "Models.h"

namespace reverb::models {

namespace {

// Part values the Guts panel may change (ReverbModel::parts), in this order.
enum { kLeakage, kSendCap, kWetCap, kDryMix };

// The supply for the triodes: 240 V of the 400 V at the transformer.
constexpr double kPreampSupply = 0.6;

// The reverb transformer, Fender 125A20B: 54.7 turns to 1, from the voltages Fender's service
// drawing of the reissue prints across it unloaded; its resistances and inductances are those of
// its replacement, Hammond's 1750A.
constexpr double kTurns = 54.7, kPrimaryOhms = 1065.0, kSecondaryOhms = 0.966, kPrimaryHenries = 31.0;

// The 12AT7's two halves in parallel, as one triode of twice the current.
constexpr Triode kDriver{{.Mu = tube::T12AT7.params.Mu, .Ex = tube::T12AT7.params.Ex, .Kg1 = tube::T12AT7.params.Kg1 / 2.0,
                          .Kp = tube::T12AT7.params.Kp, .Kvb = tube::T12AT7.params.Kvb, .Rgi = tube::T12AT7.params.Rgi / 2.0,
                          .Is = 2.0 * tube::T12AT7.params.Is},
                         {.ccg = 2.0 * tube::T12AT7.caps.ccg, .cgp = 2.0 * tube::T12AT7.caps.cgp,
                          .ccp = 2.0 * tube::T12AT7.caps.ccp}};

ReverbCircuit build(DKCircuit& dk, int in, int b, const PartValues& parts) {
    const int gnd = DKCircuit::ground;
    auto node = [&dk] { return dk.addNode(); };

    // the supplies: b feeds the transformer, d the triodes, as stiff as the amp's filter capacitors
    const int d = node();
    dk.addVcvs(d, gnd, b, gnd, kPreampSupply);

    // V1B, half the 7025: the amp's second stage, the volume control's megohm at its grid
    const int p1 = node(), k1 = node(), n1 = node();
    dk.addResistor(in, gnd, 1e6);
    addTriode(dk, p1, in, k1, tube::T12AX7);
    dk.addResistor(k1, gnd, 1.5e3);
    dk.addCapacitor(k1, gnd, 25e-6);
    dk.addResistor(p1, d, 100e3);
    dk.addCapacitor(p1, n1, 20e-9);

    // the send: 500 pF into the 12AT7, and the transformer to the pan
    const int gd = node(), pd = node(), kd = node(), pa = node(), pb = node(), sec = node(), send = node();
    dk.addCapacitor(n1, gd, parts[kSendCap] * 1e-12);
    dk.addResistor(gd, gnd, 1e6);
    addTriode(dk, pd, gd, kd, kDriver);
    dk.addResistor(kd, gnd, 2.2e3);
    dk.addCapacitor(kd, gnd, 25e-6);
    dk.addResistor(pd, pa, kPrimaryOhms);
    dk.addInductor(pa, pb, parts[kLeakage]);
    dk.addInductor(pb, b, kPrimaryHenries);
    dk.addTransformer(pb, b, sec, gnd, 1.0 / kTurns);
    dk.addResistor(sec, send, kSecondaryOhms);

    // V3A, half the 12AX7: the recovery stage, then REVERB
    const int ret = node(), pr = node(), kr = node(), pt = node(), w = node(), n2 = node();
    dk.addResistor(ret, gnd, 220e3);
    addTriode(dk, pr, ret, kr, tube::T12AX7);
    dk.addResistor(kr, gnd, 1.5e3);
    dk.addCapacitor(kr, gnd, 25e-6);
    dk.addResistor(pr, d, 100e3);
    dk.addCapacitor(pr, pt, parts[kWetCap] * 1e-9);
    const Pot reverb = addPot(dk, pt, w, gnd, 100e3);
    dk.addResistor(w, n2, 470e3);

    // the dry signal joins at the next stage's grid
    dk.addResistor(n1, n2, parts[kDryMix] * 1e6);
    dk.addCapacitor(n1, n2, 10e-12);

    // V3B, the other half: its cathode on the 47 ohm that takes the power amp's feedback in the amp
    const int p2 = node(), k2 = node(), f = node(), out = node();
    addTriode(dk, p2, n2, k2, tube::T12AX7);
    dk.addResistor(k2, f, 1.5e3);
    dk.addCapacitor(k2, f, 25e-6);
    dk.addResistor(f, gnd, 47.0);
    dk.addResistor(p2, d, 100e3);
    dk.addCapacitor(p2, out, 20e-9);

    ReverbCircuit c{.out = out, .send = send, .ret = ret};
    c.knobs[kMix] = reverb;
    c.probes = {{{"V1B plate", p1}, {"12AT7 plate", pd}, {"12AT7 cathode", kd}, {"V3A plate", pr}, {"V3B plate", p2}}};
    return c;
}

}  // namespace

const ReverbModel princeton{
    .id = "princeton",
    .name = "Black 64",
    .vcc = 400.0,
    .knobs = {{{}, {.name = "Reverb", .ohms = 100e3, .taper = kLinear, .rotation = 0.4}, {}}},
    .levelTrimDb = -52.9,  // two amp stages after the volume control: the power amp's level, not a pedal's
    .input = coil::inputA,
    .output = coil::outputB,
    .build = build,
    .parts = {{{.key = "tr_leakage", .name = "Transformer leakage", .value = 1.54, .min = 0.2, .max = 3.0, .unit = "H"},
               {.key = "c_send", .name = "Send cap", .value = 500.0, .min = 250.0, .max = 2000.0, .unit = "pF"},
               {.key = "c_wet", .name = "Recovery coupling cap", .value = 3.0, .min = 1.0, .max = 10.0, .unit = "nF"},
               {.key = "r_dry", .name = "Dry mix resistor", .value = 3.3, .min = 1.0, .max = 10.0, .unit = "M"}}},
};

}  // namespace reverb::models
