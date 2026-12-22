// Transistor and diode parameters shared by the models: the same values as
// core/spice/transistors.lib, as far as the engine's models (DKCircuit.h NpnParams:
// Ebers-Moll with Early effect and B-E and B-C leakage; DiodeParams) can hold them.
// core/spice/transistors_em.lib holds these reduced cards for the engine-vs-SPICE checks.
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "DKCircuit.h"

namespace pedal {
// The forward transit time for a transition frequency fT (Hz): 1 / (2 pi fT).
constexpr double tfAt(double ft) { return 1.0 / (2.0 * std::numbers::pi * ft); }
}  // namespace pedal

namespace pedal::npn {

inline constexpr double kNoEarly = std::numeric_limits<double>::infinity();

// The terms of the MPSA18 Gummel-Poon card that matter at audio frequencies.
inline constexpr NpnParams MPSA18{.Is = 33.58e-15, .Bf = 2365.0, .Br = 5.774, .Vaf = 100.0, .Ise = 166.7e-15, .Ne = 1.579};

// The guitarix wahs' transistors: guitarix gives only Is, Bf and Br.
inline constexpr NpnParams BC109C{.Is = 7.049e-15, .Bf = 677.0, .Br = 2.359, .Vaf = kNoEarly, .Ise = 0.0};
inline constexpr NpnParams BC368{.Is = 14.06e-15, .Bf = 187.6, .Br = 4.541, .Vaf = kNoEarly, .Ise = 0.0};

// The Morley Bad Horsie 2's transistor: the terms of the 2N3904 card in transistors.lib.
inline constexpr NpnParams N2N3904{.Is = 6.734e-15, .Bf = 416.4, .Br = 0.7371, .Vaf = 74.03, .Ise = 6.734e-15, .Ne = 1.259};

// The FuzzLab Big Muff's transistors: National's 2N5088 card, standing in for the BC239.
inline constexpr NpnParams N2N5088{.Is = 5.911e-15, .Bf = 1122.0, .Br = 1.271, .Vaf = 62.37, .Ise = 5.911e-15, .Ne = 1.394};

// 2N4401, the Diamond Compressor's detector: National's card.
inline constexpr NpnParams N2N4401{.Is = 26.03e-15, .Bf = 4292.0, .Br = 1.01, .Vaf = 90.7, .Ise = 26.03e-15, .Ne = 1.244};

}  // namespace pedal::npn

// PNP cards: the same parameters, run on reversed voltages (DKCircuit::addPnp).
namespace pedal::pnp {

// Mullard OC75 (germanium), the Tone Bender MkII's: an Ebers-Moll fit to an original unit's
// bias, no Early effect or leakage terms, and its speed (transistors.lib says how it was made).
inline constexpr NpnParams OC75{.Is = 10.6e-6, .Bf = 90.0, .Br = 2.5, .Vaf = npn::kNoEarly, .Ise = 0.0, .Tf = tfAt(0.9e6), .Cjc = 40e-12};

// Mullard OC44 (germanium), the Rangemaster's: measured (Holmes et al., DAFx-17), with its
// B-C leakage; Nf, Ikf, Rb and the capacitances left out.
inline constexpr NpnParams OC44{.Is = 1.423e-6, .Bf = 307.0, .Br = 20.27, .Vaf = 8.167, .Ise = 30.54e-9,
                                .Ne = 1.316, .Isc = 213.5e-9, .Nc = 1.258, .Tf = tfAt(15e6), .Cjc = 10.5e-12};

// Newmarket NKT275 (germanium), the Fuzz Face's. No published card: the OC44's shapes with
// the gain and leakage of a pair selected the way R.G. Keen describes (transistors.lib).
inline constexpr NpnParams NKT275{.Is = 1.423e-6, .Bf = 75.0, .Br = 20.27, .Vaf = 8.167, .Ise = 30.54e-9,
                                  .Ne = 1.316, .Isc = 1.0e-6, .Nc = 1.258, .Tf = tfAt(0.75e6), .Cjc = 60e-12};

// 2N3906, the Phase 90's Q5 (for its 2N4125): Fairchild's card (transistors.lib).
inline constexpr NpnParams N2N3906{.Is = 1.41e-15, .Bf = 180.7, .Br = 4.977, .Vaf = 18.7, .Ise = 0.0};

// MPS6519 (the Octavia): Fairchild's 2N3906 card with the MPS6519's gain (transistors.lib).
inline constexpr NpnParams MPS6519{.Is = 1.41e-15, .Bf = 240.2, .Br = 4.977, .Vaf = 18.7, .Ise = 0.0};

// 2N5087, the Small Stone's: Fairchild's card (transistors.lib), with its charges as constants.
inline constexpr NpnParams N2N5087{.Is = 6.734e-15, .Bf = 254.1, .Br = 2.683, .Vaf = 45.7, .Ise = 6.734e-15,
                                   .Ne = 1.741, .Tf = 467.8e-12, .Tr = 10.1e-9, .Cje = 7.5e-12, .Cjc = 6.2e-12};

}  // namespace pedal::pnp

namespace pedal::diode {

// 1N914 / 1N4148, National's card (its series resistance left out: DiodeParams).
inline constexpr DiodeParams D1N914{.Is = 0.1e-12, .N = 1.0};

// 1N34A germanium point-contact diode, fitted to measured parts from 1 to 100 uA
// (transistors.lib). Its reverse leakage is a resistor in the circuit, not part of this.
inline constexpr DiodeParams D1N34A{.Is = 0.4e-6, .N = 1.27};

}  // namespace pedal::diode

namespace pedal::jfet {

// 2N5952 N-channel JFET, the Phase 90's. No vendor card found: the middle of the data sheet's
// ranges (Fairchild: Idss 4..8 mA, Vgs(off) -1.3..-3.5 V), Idss 6 mA at Vto -2.5 V. Its
// transconductance at Vgs = 0, 2 Idss / |Vto| = 4.8 mS, is inside the sheet's 2..6.5 mS.
inline constexpr JfetParams N2N5952{.Vto = -2.5, .Beta = 6e-3 / (2.5 * 2.5), .Lambda = 4e-3, .Is = 1e-14};

// 2N5457 N-channel JFET, the Orange Squeezer's. Fitted to the DC voltages General Guitar Gadgets
// measured in theirs (Q1: 1.5 V from gate to source at 0.62 mA), with a transconductance
// parameter between National's card (1.125 mA/V^2) and what holds Idss, 5 mA, at the data
// sheet's upper limit (1..5 mA; Vgs(off) -0.5..-6 V). Lambda is National's.
inline constexpr JfetParams N2N5457{.Vto = -2.3, .Beta = 5e-3 / (2.3 * 2.3), .Lambda = 2.3e-3, .Is = 1e-14};

}  // namespace pedal::jfet

namespace pedal::ota {

// The OTA of RCA's CA3094 (a CA3080's), the Small Stone's, as Intersil's data sheet (FN598)
// gives it at its 100 uA: the bias pin at 0.68 V (Is = 100 uA / exp(0.68 V / Vt)), the
// transconductance 2.2 mS typical (1.65 .. 2.75), 1.14 times an ideal pair's 100 uA / 2 Vt.
inline constexpr double kCA3094Gm = 2.2e-3;
inline constexpr OtaParams CA3094{.Is = 0.382e-15, .gain = kCA3094Gm / (100e-6 / (2.0 * kThermalVoltage))};

// RCA's CA3080, the Dyna Comp's and the Ross's: Intersil's data sheet (FN475) has the bias pin at
// 0.71 V at 500 uA (Is = 500 uA / exp(0.71 V / Vt)); its transconductance taken as the ideal
// pair's, Iabc / 2 Vt.
inline constexpr OtaParams CA3080{.Is = 0.598e-15, .gain = 1.0};

}  // namespace pedal::ota

namespace pedal {

// Changing a card's gain, leakage and speed: the Guts panel's transistor parts.

// The collector-base leakage with the emitter open, as data books and testers quote it (Icbo):
// Is (1/Br + 1/(Bf + 1)) + Isc.
constexpr double icbo(const NpnParams& p) { return p.Is * (1.0 / p.Br + 1.0 / (p.Bf + 1.0)) + p.Isc; }

constexpr NpnParams withGain(NpnParams p, double bf) {
    p.Bf = bf;
    return p;
}

// Icbo `amps`: Isc makes up the difference, so it never goes below what Is and Br leak alone.
inline NpnParams withLeakage(NpnParams p, double amps) {
    p.Isc = 0.0;
    p.Isc = std::max(0.0, amps - icbo(p));
    return p;
}

// Transition frequency fT (Hz).
constexpr NpnParams withFt(NpnParams p, double hz) {
    p.Tf = tfAt(hz);
    return p;
}

// A JFET's pinch-off |Vp| (V) and Idss (A), as data sheets give them: its threshold and its
// transconductance parameter set to match.
constexpr JfetParams withPinchOff(JfetParams p, double vp, double idss) {
    p.Vto = -vp;
    p.Beta = idss / (vp * vp);
    return p;
}

// Emission coefficient n, with Is moved so the forward voltage at 1 mA stays the card's: a
// softer (n > 1) or harder knee around the same conduction point.
inline DiodeParams withKnee(DiodeParams d, double n) {
    const double vf = d.N * d.Vt * std::log(1e-3 / d.Is + 1.0);
    d.Is = 1e-3 / (std::exp(vf / (n * d.Vt)) - 1.0);
    d.N = n;
    return d;
}

}  // namespace pedal
