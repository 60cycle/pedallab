// What a fuzz model is: its circuit and its knobs.
//
// A model is plain data plus a function that adds its circuit to a DKCircuit. It does not
// deal with the guitar, the amp or the sample rate: fuzz::Fuzz does that the same way for
// every model.
#pragma once

#include <array>

#include "DKCircuit.h"
#include "Model.h"
#include "Parts.h"
#include "Pot.h"
#include "Transistors.h"

namespace fuzz {

// The circuit simulator and its parts (core/dsp), used throughout the fuzz code.
using namespace pedal;

// The knobs (pedal::KnobSpec, core/dsp/Model.h), their pots in FuzzCircuit::knobs.
inline constexpr int kMaxKnobs = 3;

// Part values the Guts panel may change (pedal::PartSpec, core/dsp/Parts.h): transistor gain,
// leakage and speed, and the resistors builders select on test.
inline constexpr int kMaxParts = 6;
using PartValues = std::array<double, kMaxParts>;  // in FuzzModel::parts order

// A germanium transistor's card at a part's gain (Bf), leakage (Icbo, uA) and fT (MHz): the
// units the Guts panel's parts are in.
inline NpnParams germanium(const NpnParams& card, double gain, double icboMicro, double ftMega) {
    return withFt(withLeakage(withGain(card, gain), icboMicro * 1e-6), ftMega * 1e6);
}

// Nodes whose DC voltage the Guts panel shows (pedal::Probe, core/dsp/Model.h).
inline constexpr int kMaxProbes = 4;

// What a model's build function returns.
struct FuzzCircuit {
    int out = -1;  // output node (before the amp's input load, which the engine adds)
    std::array<Pot, kMaxKnobs> knobs{};  // in FuzzModel::knobs order
    std::array<Probe, kMaxProbes> probes{};
};

struct FuzzModel {
    // Stable key, saved in projects and used on the command line. Never change or reuse one.
    const char* id;
    // Shown to the user.
    const char* name;

    double vcc = 9.0;  // supply voltage
    std::array<KnobSpec, kMaxKnobs> knobs{};

    // Gain after the circuit, so every model plays about as loud as the first. Applied by the
    // plugin, not by Fuzz (which stays the circuit that SPICE validates).
    double levelTrimDb = 0.0;

    // Adds the circuit. `in`: the input jack (after the guitar), `vcc`: the supply node,
    // `parts`: the values of `parts` below (the model's own, or changed).
    FuzzCircuit (*build)(DKCircuit& dk, int in, int vcc, const PartValues& parts);

    // Part values that may be changed, read by build() from `parts`.
    std::array<PartSpec, kMaxParts> parts{};

    PartValues defaultParts() const { return pedal::defaultParts(parts); }
    int numParts() const { return pedal::numParts(parts); }

    int numKnobs() const {
        int n = 0;
        while (n < kMaxKnobs && knobs[(size_t)n].name != nullptr) ++n;
        return n;
    }
};

}  // namespace fuzz
