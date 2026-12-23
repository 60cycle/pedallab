// Runs any compressor model: guitar (or line) source -> the model's circuit -> amp input.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's
// state into the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <array>

#include "CompModel.h"
#include "DKCircuit.h"
#include "Source.h"

namespace comp {

using CompConfig = EngineConfig<PartValues>;

// Pot positions t (0..1, see pedal::Pot) of the model's knobs, by role.
using Positions = std::array<double, kMaxKnobs>;

// The pots' positions for the knobs as the player turns them: rotations 0..1 (the model's tapers).
Positions positionsFor(const CompModel& model, const std::array<double, kMaxKnobs>& rotations);

class Comp {
public:
    // Starts at the circuit's DC operating point (at rest: full gain) with the pots where
    // setPositions() put them (before the first prepare, or for the same model), or else at the
    // model's starting rotations.
    void prepare(const CompModel& model, double sampleRate, const CompConfig& config = {});

    void setControls(const std::array<double, kMaxKnobs>& rotations);  // positionsFor() these; needs prepare()
    // The pots' positions directly (the SPICE references sweep these). One matrix update.
    void setPositions(const Positions& t);

    double process(double vin);

    // How far the last sample's gain is below the gain at rest (dB, 0 or more).
    double reductionDb() const;

    const DKCircuit& circuit() const { return dk; }
    // The model's probes (CompCircuit::probes) at the DC operating point prepare() found.
    const std::array<BiasPoint, kMaxProbes>& bias() const { return bias_; }

private:
    const CompModel* model_ = nullptr;
    PartValues parts{};
    DKCircuit dk;
    std::array<Pot, kMaxKnobs> pots{};
    Positions pos{};
    bool positionsSet = false, prepared = false;
    InputStage input;
    double control = 0.0, restGain = 1.0;
    OpticalGain optical;
    VactrolCell cell;
    std::array<BiasPoint, kMaxProbes> bias_{};
};

}  // namespace comp
