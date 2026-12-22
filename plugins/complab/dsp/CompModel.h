// What a compressor model is: its circuit and its knobs.
//
// A model is plain data plus a function that adds its circuit to a DKCircuit. It does not
// deal with the guitar, the amp or the sample rate: comp::Comp does that the same way for
// every model.
#pragma once

#include <array>

#include "DKCircuit.h"
#include "Model.h"
#include "Optics.h"
#include "Parts.h"
#include "Pot.h"
#include "Transistors.h"

namespace comp {

// The circuit simulator and its parts (core/dsp), used throughout the compressor code.
using namespace pedal;

// The knobs (pedal::KnobSpec, core/dsp/Model.h) by role, their pots in CompCircuit::knobs: the
// output level, how much it compresses, its tone. A model without one leaves its name nullptr.
enum { kVolume, kSustain, kEq, kMaxKnobs };

// Part values the Guts panel may change (pedal::PartSpec, core/dsp/Parts.h).
inline constexpr int kMaxParts = 6;
using PartValues = std::array<double, kMaxParts>;  // in CompModel::parts order

// Nodes whose DC voltage the Guts panel shows (pedal::Probe, core/dsp/Model.h).
inline constexpr int kMaxProbes = 4;

// A vactrol whose photocell sets the gain, its LED lit by the same circuit: the engine reads the
// LED's current as the control voltage over the resistor it flows through, steps the cell with it
// and gives the circuit its conductance for the next sample.
struct OpticalGain {
    int cell = -1;  // DKCircuit::addConductance's id; -1: the model has none
    double ohms = 0.0;
    VactrolParams params;
};

// What a model's build function returns.
struct CompCircuit {
    int out = -1;  // output node (before the amp's input load, which the engine adds)
    // The voltage that sets the gain, between these nodes: CompModel::gain reads it.
    int control = -1, controlRef = DKCircuit::ground;
    OpticalGain optical{};  // then CompModel::gain reads the cell's conductance (S) instead
    std::array<Pot, kMaxKnobs> knobs{};  // by role
    std::array<Probe, kMaxProbes> probes{};
};

struct CompModel {
    // Stable key, saved in projects and used on the command line. Never change or reuse one.
    const char* id;
    // Shown to the user.
    const char* name;

    double vcc = 9.0;  // supply voltage
    std::array<KnobSpec, kMaxKnobs> knobs{};

    // Gain after the circuit, so every model plays about as loud as the first. Applied by the
    // plugin, not by Comp (which stays the circuit that SPICE validates).
    double levelTrimDb = 0.0;

    // Adds the circuit. `in`: the input jack (after the guitar), `vcc`: the supply node,
    // `parts`: the values of `parts` below (the model's own, or changed).
    CompCircuit (*build)(DKCircuit& dk, int in, int vcc, const PartValues& parts);

    // The gain at this control voltage (or conductance, CompCircuit::optical), for a small signal, in any unit: the gain reduction is its
    // ratio to the gain at rest.
    double (*gain)(double control, const PartValues& parts);

    // Part values that may be changed, read by build() from `parts`.
    std::array<PartSpec, kMaxParts> parts{};

    PartValues defaultParts() const { return pedal::defaultParts(parts); }
    int numParts() const { return pedal::numParts(parts); }
};

}  // namespace comp
