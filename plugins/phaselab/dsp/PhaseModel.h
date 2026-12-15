// What a phaser model is: its circuits, its knobs, its Mode switch and the part values the
// Guts panel may change.
//
// A model is plain data plus two functions that build its circuits: the audio path, and the
// LFO that sweeps it. They meet in one of three ways, every sample:
//  - control voltages (the Phase 90's JFET gates): phase::Phaser holds each control node of
//    the audio path at an LFO output's voltage. Nothing flows back: gates draw no current.
//  - light: a lamp in the LFO circuit lights photocells (LDRs) in the audio path (the
//    Uni-Vibe), or an LED lights a vactrol's cell (the Tremulator). Phaser steps the lamp's
//    filament and the cells (core/dsp/Optics.h).
//  - a bias current (the Small Stone): the LFO drives a current into the bias pins of the
//    audio path's transconductance amplifiers (OTAs), tied together, and each takes an equal
//    share. Phaser sets their bias; the pins are diodes the LFO circuit holds (in its model).
// The guitar, the amp and the sample rate are Phaser's, the same for every model.
#pragma once

#include <array>

#include "DKCircuit.h"
#include "Optics.h"
#include "Parts.h"
#include "Pot.h"
#include "Transistors.h"

namespace phase {

// The circuit simulator and its parts (core/dsp), used throughout the phaser code.
using namespace pedal;

// In the models' netlists: ground; a switch's contact closed and open, as a variable resistor
// (AudioPath::addMode); a gigohm that holds a node touching nothing but junctions or capacitors,
// which the circuit's linear part must not leave floating (SPICE puts its gmin, a picosiemens,
// across every junction).
inline constexpr int gnd = DKCircuit::ground;
inline constexpr double kClosed = 1e-3, kOpen = DKCircuit::kOpen;
inline constexpr double kHold = 1e9;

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

inline constexpr int kMaxControls = 1;  // voltages from the LFO into the audio path
inline constexpr int kMaxCells = 4;     // photocells the LFO's lamp or LED lights
inline constexpr int kMaxOtas = 4;      // OTAs the LFO's bias current biases
inline constexpr int kMaxStages = 6;    // circuits in an audio path

// Part values the Guts panel may change (pedal::PartSpec, core/dsp/Parts.h).
inline constexpr int kMaxParts = 6;
using PartValues = std::array<double, kMaxParts>;  // in PhaseModel::parts order

// A node whose DC voltage the Guts panel shows, at the circuit's operating point (for the LFO:
// the middle of its swing, where it starts). For the audio path: in its circuit `stage`.
struct Probe {
    const char* name = nullptr;  // nullptr: unused slot
    int node = -1;
    int stage = 0;
};
inline constexpr int kMaxProbes = 2;  // per side: audio path, LFO

// The audio path, as a model's build function makes it: one circuit, or a chain of them, split
// where the signal enters a high input impedance (a big circuit costs more than the sum of its
// parts: the Newton solve grows with the cube of its junctions). Phaser runs the circuits in
// order every sample; a voltage carried from one into a later one is a source there.
class AudioPath {
public:
    virtual DKCircuit& dk() = 0;     // the circuit being built
    virtual int vcc() const = 0;     // its supply node
    virtual int stage() const = 0;   // its index, from 0

    // Ends this circuit at `node` and starts the next with it: a source there holds the
    // node's voltage (its node returned). The rest of the path then draws nothing from the
    // node: give this circuit a copy of what it would draw.
    virtual int split(int node) = 0;
    // `node` of an earlier circuit, on a source in this one (its node returned).
    virtual int carry(int stage, int node) = 0;
    // A node of a later circuit, on a source in this one (its node returned): its voltage a
    // sample before, extrapolated (2 v[n-1] - v[n-2]). Only for a weak coupling back along the
    // path: a load here whose current depends on a later circuit's voltage. `key` names it until
    // the later circuit gives the node with returnFrom().
    virtual int later(int key) = 0;
    virtual void returnFrom(int key, int node) = 0;

    virtual void setOutput(int node) = 0;  // in the last circuit (Phaser adds the amp)
    // A control node: a source holding it at the LFO's output k, k the order of these calls.
    virtual void addControl(int node) = 0;
    // Photocell k (in the order of these calls) between a and b, lit by the LFO's lamp.
    virtual void addCell(int a, int b, const PhotocellParams& cell) = 0;
    // Or a vactrol's cell, lit by the LFO's LED (LfoCircuit::led): photocell k as well.
    virtual void addVactrol(int a, int b, const VactrolParams& cell) = 0;
    // An OTA (DKCircuit::addOta) whose bias is an equal share of the LFO's bias current
    // (LfoCircuit::bias). Returns its id in this circuit.
    virtual int addOta(int inPos, int inNeg, int out, const OtaParams& p) = 0;
    // A knob's pot (addPot or addRheostat), by role.
    virtual void setKnob(int role, const Pot& pot) = 0;
    // A contact of the Mode switch: a variable resistor (DKCircuit id) and its resistance with
    // the switch up and down (kClosed, kOpen). Four at most (a changeover, and a copy
    // of it in an earlier circuit).
    virtual void addMode(int resistor, double up, double down) = 0;
    virtual void addProbe(const char* name, int node) = 0;

protected:
    ~AudioPath() = default;
};

// What the LFO circuit's build function returns.
struct LfoCircuit {
    // A current the circuit gives the audio path: through a resistor of `ohms` from node a to
    // node b, sensed as its voltage. a -1: none.
    struct Current {
        int a = -1, b = -1;
        double ohms = 0.0;
    };
    std::array<int, kMaxControls> outputs{};  // the nodes whose voltages drive the controls
    std::array<Pot, kMaxKnobs> knobs{};       // the knobs in this circuit, by role; others unset
    // An oscillator's DC operating point is its unstable middle, where it would stay: the
    // input (DKCircuit::addVoltageSource) of a source the model puts in its loop, which
    // Phaser sets to 1 V for the first sample and 0 V after, to start it.
    int kick = -1;
    // The lamp (a DKCircuit conductance, -1: none): its filament, which Phaser heats.
    int lamp = -1;
    LampParams lampParams{};
    // The LED of a vactrol (AudioPath::addVactrol): its current, the resistor in series with it.
    Current led{};
    // The bias current of the audio path's OTAs (AudioPath::addOta), from a resistor whose far
    // side the circuit ends at the OTAs' bias pins (their diodes, all of them, to ground).
    Current bias{};
    // Contacts of the Mode switch in this circuit, as AudioPath::addMode (the Small Stone's
    // COLOR has a pole here): a variable resistor and its resistance up and down. id -1: none.
    struct Contact {
        int id = -1;
        double up = 0.0, down = 0.0;
    };
    std::array<Contact, 2> contacts{};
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
    // them; AudioPath::addMode adds the switch). No names: the model has no switch.
    std::array<const char*, 2> modes{};

    // Gain after the circuit, so every model plays about as loud as the first (phasetool loudness:
    // a plucked riff, K-weighted, against the Phase 90's two modes). Applied by the plugin, not
    // by Phaser (which stays the circuit that SPICE validates).
    double levelTrimDb = 0.0;

    double lfoVcc = 0.0;  // the LFO circuit's supply, if not vcc

    // Build the circuits. `in`: the input jack (after the guitar), in the path's first circuit;
    // `vcc`: the LFO's supply node; `parts`: the values of `parts` below (the model's own, or
    // changed).
    void (*build)(AudioPath& path, int in, const PartValues& parts);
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
    double lfoSupply() const { return lfoVcc > 0.0 ? lfoVcc : vcc; }
    // Knob i's pot position at this rotation.
    double knobToPot(int i, double rotation) const { return taper(rotation, knobs[(size_t)i].taper); }
};

}  // namespace phase
