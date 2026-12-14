// Runs any phaser model: guitar (or line) source -> the model's audio circuit -> amp input,
// swept by the model's LFO circuit.
//
// The two circuits run at the same rate, the LFO's first: each sample the audio circuit's
// control nodes are held at the LFO's output voltages. The LFO is small, so running it at the
// audio rate costs little, and its op-amp's fast feedback (the Phase 90's C8) settles in a
// few samples there, where a lower rate would leave it ringing.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's state
// into the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <array>
#include <optional>

#include "DKCircuit.h"
#include "PhaseModel.h"
#include "Source.h"

namespace phase {

struct PhaserConfig {
    Source source = Source::SingleCoil;
    // With a pickup source, undo the pickup response already in a DI recording
    // (see DiCompensation). Off: the input is taken as the pickup's own voltage.
    bool diCompensation = true;
    // Part values (PhaseModel::parts); the model's own if not set.
    std::optional<PartValues> parts;
};

// A probe's DC voltage at the operating point (AudioCircuit::probes, then LfoCircuit::probes).
struct BiasPoint {
    const char* name = nullptr;  // nullptr: unused slot
    double volts = 0.0;
};
using Bias = std::array<BiasPoint, 2 * kMaxProbes>;

// Pot positions t (0..1, see pedal::Pot) of the model's knobs, by role.
using Positions = std::array<double, kMaxKnobs>;

// The pots' positions for the knobs as the player turns them: rotations 0..1 (the model's
// tapers).
Positions positionsFor(const PhaseModel& model, const std::array<double, kMaxKnobs>& rotations);

class Phaser {
public:
    // Starts at the circuits' DC operating points (the LFO at the middle of its swing) with
    // the pots and the switch where setPositions() and setMode() put them (before the first
    // prepare, or for the same model), or else at the model's starting rotations and the
    // switch up.
    void prepare(const PhaseModel& model, double sampleRate, const PhaserConfig& config = {});

    // positionsFor() these. Needs prepare().
    void setControls(const std::array<double, kMaxKnobs>& rotations);
    // The pots' positions directly (the SPICE references sweep these). One matrix update.
    void setPositions(const Positions& t);
    const Positions& positions() const { return pos; }
    void setMode(int position);  // the Mode switch: 0 up, 1 down
    int mode() const { return mode_; }

    // Holds the controls at these voltages, the LFO's own ignored: the static responses the
    // SPICE reference checks. nullopt: the LFO drives them again.
    void holdControls(std::optional<std::array<double, kMaxControls>> volts) { held = volts; }

    double process(double vin);

    // The control voltages of the last sample (the JFET gates), and the LFO's alone.
    double control(int k) const { return u[(size_t)(2 + k)]; }
    double lfoOutput(int k) const { return lfoY[(size_t)k]; }

    const PhaseModel& model() const { return *model_; }
    const DKCircuit& circuit() const { return audio; }
    const DKCircuit& lfoCircuit() const { return lfo; }
    // The models' probes at the DC operating points prepare() found.
    const Bias& bias() const { return bias_; }

private:
    void applyPots();

    const PhaseModel* model_ = nullptr;
    DKCircuit audio, lfo;
    AudioCircuit core;
    LfoCircuit sweep;
    int numControls = 0;
    // Audio inputs: signal, supply, then the controls. LFO inputs: supply, then its kick.
    std::array<double, 2 + kMaxControls> u{};
    std::array<double, 2> lfoU{};
    std::array<double, kMaxControls> lfoY{};
    std::optional<std::array<double, kMaxControls>> held;
    Positions pos{};
    int mode_ = 0;
    bool positionsSet = false, prepared = false;
    bool useComp = false;
    DiCompensation comp;
    Bias bias_{};
};

}  // namespace phase
