// What a phaser model is: its two circuits, its knobs, its Mode switch and the part values
// the Guts panel may change.
//
// A model is plain data plus two functions that add its circuits to DKCircuits: the audio
// path, and the LFO that sweeps it. They meet at control voltages (the Phase 90's JFET
// gates): phase::Phaser holds each of the audio circuit's control nodes at an LFO output's
// voltage, every sample. Nothing flows back: the LFO drives gates, which draw no current. The
// guitar, the amp and the sample rate are Phaser's, the same for every model.
#pragma once

#include <array>

#include "DKCircuit.h"
#include "Parts.h"
#include "Pot.h"
#include "Transistors.h"

namespace phase {

// The circuit simulator and its parts (core/dsp), used throughout the phaser code.
using namespace pedal;

// The pedal's knobs by role, in this order: SPEED, DEPTH (the Uni-Vibe's Intensity). A model
// without one leaves its name nullptr: the plugin's knob then does nothing.
inline constexpr int kMaxKnobs = 2;
inline constexpr int kSpeed = 0, kDepth = 1;

// A knob on the pedal: a pot in one of the circuits (added with addPot or addRheostat) whose
// position is taper(rotation, taper) (core/dsp/Pot.h), so rotation 1, fully clockwise, puts
// the wiper at end B.
struct KnobSpec {
    const char* name = nullptr;  // nullptr: the model has no such knob
    double ohms = 0.0;
    double taper = kLinear;
    double rotation = 0.5;  // where the knob starts
};

inline constexpr int kMaxControls = 1;  // voltages from the LFO into the audio circuit

// Part values the Guts panel may change (pedal::PartSpec, core/dsp/Parts.h).
inline constexpr int kMaxParts = 6;
using PartValues = std::array<double, kMaxParts>;  // in PhaseModel::parts order

// A node whose DC voltage the Guts panel shows, at the circuit's operating point (for the LFO:
// the middle of its swing, where it starts).
struct Probe {
    const char* name = nullptr;  // nullptr: unused slot
    int node = -1;
};
inline constexpr int kMaxProbes = 2;  // per circuit

// What the audio circuit's build function returns.
struct AudioCircuit {
    int out = -1;  // output node (before the amp's input load, which Phaser adds)
    // The nodes the LFO's outputs hold, in LfoCircuit::outputs order: Phaser puts a voltage
    // source from ground on each.
    std::array<int, kMaxControls> controls{};
    std::array<Pot, kMaxKnobs> knobs{};  // the knobs in this circuit, by role; others unset
    // The Mode switch: a variable resistor (DKCircuit id, -1: none) and its resistance with the
    // switch up and down (DKCircuit::kOpen: open).
    int mode = -1;
    std::array<double, 2> modeOhms{};
    std::array<Probe, kMaxProbes> probes{};
};

// What the LFO circuit's build function returns.
struct LfoCircuit {
    std::array<int, kMaxControls> outputs{};  // the nodes whose voltages drive the controls
    std::array<Pot, kMaxKnobs> knobs{};       // the knobs in this circuit, by role; others unset
    // An oscillator's DC operating point is its unstable middle, where it would stay: the
    // input (DKCircuit::addVoltageSource) of a source the model puts in its loop, which
    // Phaser sets to 1 V for the first sample and 0 V after, to start it.
    int kick = -1;
    std::array<Probe, kMaxProbes> probes{};
};

struct PhaseModel {
    // Stable key, saved in projects and used on the command line. Never change or reuse one.
    const char* id;
    // Shown to the user.
    const char* name;

    double vcc = 9.0;  // supply voltage
    std::array<KnobSpec, kMaxKnobs> knobs{};

    // The Mode switch's two positions, up and down, as the model names them (the editor draws
    // them; AudioCircuit::mode is the switch). No names: the model has no switch.
    std::array<const char*, 2> modes{};

    // Gain after the circuit, so every model plays about as loud as the first. Applied by the
    // plugin, not by Phaser (which stays the circuit that SPICE validates).
    double levelTrimDb = 0.0;

    // Add the circuits. `in`: the input jack (after the guitar), `vcc`: the supply node (each
    // circuit has its own), `parts`: the values of `parts` below (the model's own, or changed).
    AudioCircuit (*build)(DKCircuit& dk, int in, int vcc, const PartValues& parts);
    LfoCircuit (*buildLfo)(DKCircuit& dk, int vcc, const PartValues& parts);

    // Part values that may be changed, read by the build functions from `parts`.
    std::array<PartSpec, kMaxParts> parts{};

    PartValues defaultParts() const {
        PartValues v{};
        for (size_t i = 0; i < v.size(); ++i) v[i] = parts[i].value;
        return v;
    }
    int numParts() const {
        int n = 0;
        while (n < kMaxParts && parts[(size_t)n].name != nullptr) ++n;
        return n;
    }
    bool hasKnob(int role) const { return knobs[(size_t)role].name != nullptr; }
    bool hasModes() const { return modes[0] != nullptr; }
    // Knob i's pot position at this rotation.
    double knobToPot(int i, double rotation) const { return taper(rotation, knobs[(size_t)i].taper); }
};

}  // namespace phase
