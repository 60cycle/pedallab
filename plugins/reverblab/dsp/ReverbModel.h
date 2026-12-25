// What a spring reverb model is: its circuit, its knobs and where its tank plugs in.
//
// A model is plain data plus a function that adds its circuit to a DKCircuit. It does not deal
// with the guitar, the amp, the tank's springs or the sample rate: reverb::Reverb does that the
// same way for every model.
#pragma once

#include <array>

#include "DKCircuit.h"
#include "Model.h"
#include "Parts.h"
#include "Pot.h"
#include "Tank.h"
#include "Tubes.h"

namespace reverb {

// The circuit simulator and its parts (core/dsp), used throughout the reverb code.
using namespace pedal;

// The knobs (pedal::KnobSpec, core/dsp/Model.h) by role, their pots in ReverbCircuit::knobs: how
// hard the tank is driven, how much of it is mixed in, its tone. A model without one leaves its
// name nullptr.
enum { kDwell, kMix, kTone, kMaxKnobs };

// Part values the Guts panel may change (pedal::PartSpec, core/dsp/Parts.h).
inline constexpr int kMaxParts = 6;
using PartValues = std::array<double, kMaxParts>;  // in ReverbModel::parts order

// Nodes whose DC voltage the Guts panel shows (pedal::Probe, core/dsp/Model.h).
inline constexpr int kMaxProbes = 6;

// What a model's build function returns.
struct ReverbCircuit {
    int out = -1;  // output node (before the amp's input load, which the engine adds)
    // The tank's two plugs: the engine puts the pan's input coil between `send` and `sendRef`, and
    // its output coil, with the voltage the springs induce in it, between `ret` and `retRef`.
    int send = -1, sendRef = DKCircuit::ground;
    int ret = -1, retRef = DKCircuit::ground;
    std::array<Pot, kMaxKnobs> knobs{};  // by role
    std::array<Probe, kMaxProbes> probes{};
};

struct ReverbModel {
    // Stable key, saved in projects and used on the command line. Never change or reuse one.
    const char* id;
    // Shown to the user.
    const char* name;

    double vcc = 9.0;  // supply voltage (a tube unit's B+)
    std::array<KnobSpec, kMaxKnobs> knobs{};

    // Gain after the circuit, so every model plays about as loud as the first. Applied by the
    // plugin, not by Reverb (which stays the circuit that SPICE validates).
    double levelTrimDb = 0.0;

    // The pan's coils this circuit was built for (the second and third characters of its pan's
    // type code): any pan with them fits.
    Coil input, output;

    // Adds the circuit. `in`: the input jack (after the guitar), `vcc`: the supply node,
    // `parts`: the values of `parts` below (the model's own, or changed).
    ReverbCircuit (*build)(DKCircuit& dk, int in, int vcc, const PartValues& parts);

    // Part values that may be changed, read by build() from `parts`.
    std::array<PartSpec, kMaxParts> parts{};

    PartValues defaultParts() const { return pedal::defaultParts(parts); }
    int numParts() const { return pedal::numParts(parts); }
};

}  // namespace reverb
