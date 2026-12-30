// What an analog echo model is: its circuits, its line (bucket-brigade chips and the clock that runs
// them, or a tape), its knobs, its Mode switch and the part values the Guts panel may change.
//
// A model is plain data plus the functions that build its circuits and time its line. Its circuit
// comes in a few parts, run in order every sample: they are split at the line, and where an op-amp's
// output drives the next if that saves work (each part takes the solver two steps or more a sample,
// however little is in it; each step costs more with every transistor, clamp and compander). A line's
// output is known before its input, so what follows the line runs first and what it feeds back is
// there, in the same sample, for what leads into it. The guitar, the amp and the sample
// rate are echo::Echo's, the same for every model.
#pragma once

#include <array>

#include "Bbd.h"
#include "Compander.h"
#include "DKCircuit.h"
#include "Model.h"
#include "OpAmp.h"
#include "Parts.h"
#include "Pot.h"
#include "Tape.h"
#include "Transistors.h"

namespace echo {

// The circuit simulator and its parts (core/dsp), used throughout the echo code.
using namespace pedal;

inline constexpr int gnd = DKCircuit::ground;
// A switch's contact, closed and open, as a variable resistor (LfoCircuit::Contact).
inline constexpr double kClosed = 1e-3, kOpen = DKCircuit::kOpen;

// The knobs (pedal::KnobSpec, core/dsp/Model.h) by role: how long, how often, how loud; the input's
// own gain; how far the delay is swept. A model without one leaves its name nullptr: the editor
// tapes over that knob. TIME is the clock's pot or the tape's slide (EchoModel::clock, slide), and a
// tape's DEPTH how uneven it runs (EchoModel::wear); the others are pots in the circuits.
enum { kTime, kRepeats, kMix, kGain, kDepth, kMaxKnobs };

// Part values the Guts panel may change (pedal::PartSpec, core/dsp/Parts.h).
inline constexpr int kMaxParts = 8;
using PartValues = std::array<double, kMaxParts>;  // in EchoModel::parts order

inline constexpr int kMaxProbes = 6;  // nodes whose DC voltage the Guts panel shows (pedal::Probe)
inline constexpr int kMaxCircuits = 7;
inline constexpr int kMaxChips = 2;   // in the line, on one clock

// The audio circuit, as a model's build function makes it.
class EchoPath {
public:
    virtual DKCircuit& dk() = 0;  // the circuit being built
    // The guitar in this circuit: the node of the input jack. Once.
    virtual int guitar() = 0;
    // A node of it held at a fixed voltage: a supply, a bias a big capacitor holds, a reference.
    virtual int supply(double volts) = 0;
    // Ends this circuit and starts the next.
    virtual void next() = 0;
    // `node` of an earlier circuit, on a source in this one (its node returned): that circuit does
    // not feel what hangs on it here, so an op-amp's output, or give it a copy of the load.
    virtual int carry(int circuit, int node) = 0;
    // Chip k's output, behind its own resistance (its node returned), and its input pin, in this
    // circuit or a later one. The chips are numbered in the order the signal goes through them.
    virtual int fromChip(int k, const BbdParams& p) = 0;
    virtual void toChip(int k, int node) = 0;
    // The tape in place of chip k: the play head's winding (its voltage's node returned; the
    // winding's inductance and resistance are the circuit's), and the record head's current, as
    // the voltage at `node` on `ohms` to ground.
    virtual int fromTape(int k, const TapeParams& p) = 0;
    virtual void toTape(int k, int node, double ohms) = 0;
    // Half an NE570 (Compander.h).
    virtual void addCompander(const CompanderPins& pins, double farads) = 0;
    virtual void setKnob(int role, const Pot& pot) = 0;
    virtual void setOutput(int node) = 0;  // the output jack (Echo adds the amp)
    // Where the signal is on its way into the line, before what comes back: in the guitar's circuit.
    virtual void setDry(int node) = 0;
    virtual void addProbe(const char* name, int node) = 0;

protected:
    ~EchoPath() = default;
};

// What a model's LFO build function returns: its circuit is run a few thousand times a second.
struct LfoCircuit {
    int out = -1, ref = gnd;  // the voltage between them is what the clock is swept by
    Pot depth;                // the DEPTH knob's pot
    // The input (DKCircuit::addVoltageSource) of a source in the oscillator's loop, at 1 V for the
    // first sample and 0 V after: it starts it, whose DC operating point is its unstable middle.
    int kick = -1;
    // The Mode switch's contacts: a variable resistor and its resistance with the switch up and
    // down (kClosed, kOpen). id -1: none.
    struct Contact {
        int id = -1;
        double up = 0.0, down = 0.0;
    };
    std::array<Contact, 2> contacts{};
};

struct EchoModel {
    // Stable key, saved in projects and used on the command line. Never change or reuse one.
    const char* id;
    // Shown to the user.
    const char* name;

    std::array<KnobSpec, kMaxKnobs> knobs{};
    // The Mode switch's two positions, up and down; no names: the model has no switch.
    std::array<const char*, 2> modes{};

    // Gain after the circuit, so every model plays about as loud as the first. Applied by the
    // plugin, not by Echo (which stays the circuit that SPICE validates).
    double levelTrimDb = 0.0;

    // Builds the circuits. `parts`: the values of `parts` below (the model's own, or changed).
    void (*build)(EchoPath& path, const PartValues& parts);
    // A line of chips: its stages in all (a clock at f makes a delay of stages / (2 f)), and its
    // clock (Hz) with the TIME pot at t (0..1) and the LFO at `volts`.
    int stages = 0;
    double (*clock)(double t, double volts, const PartValues& parts) = nullptr;
    // A tape: the delay between its heads (s) with the slide at t, and how uneven it runs with
    // DEPTH at d (Tape::setWear).
    double (*slide)(double t, const PartValues& parts) = nullptr;
    double (*wear)(double d) = nullptr;
    // The LFO on its supply node, or nullptr: the clock is steady.
    LfoCircuit (*buildLfo)(DKCircuit& dk, int vcc, const PartValues& parts) = nullptr;
    double lfoVcc = 0.0;

    // How loud each repeat is against the one before, for a quiet signal of a few hundred hertz,
    // with the REPEATS pot at t: what the editor's lamps fade by (echotool repeats measures it).
    double (*fade)(double t);

    // Part values that may be changed, read by the functions above from `parts`.
    std::array<PartSpec, kMaxParts> parts{};

    PartValues defaultParts() const { return pedal::defaultParts(parts); }
    int numParts() const { return pedal::numParts(parts); }
    bool hasKnob(int role) const { return knobs[(size_t)role].name != nullptr; }
    bool hasModes() const { return modes[0] != nullptr; }
};

}  // namespace echo
