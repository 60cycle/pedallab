// Runs any fuzz model: guitar (or line) source -> the model's circuit -> amp input.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's
// state into the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <array>
#include <optional>

#include "DKCircuit.h"
#include "FuzzModel.h"
#include "Source.h"

namespace fuzz {

struct FuzzConfig {
    Source source = Source::SingleCoil;
    // With a pickup source, undo the pickup response already in a DI recording
    // (see DiCompensation). Off: the input is taken as the pickup's own voltage.
    bool diCompensation = true;
    // Part values (FuzzModel::parts); the model's own if not set.
    std::optional<PartValues> parts;
};

// A probe's DC voltage at the operating point (FuzzCircuit::probes).
struct BiasPoint {
    const char* name = nullptr;  // nullptr: unused slot
    double volts = 0.0;
};

// Pot positions t (0..1, see pedal::Pot): the model's knobs, then the guitar's volume.
inline constexpr int kGuitarVolume = kMaxKnobs;
using Positions = std::array<double, kMaxKnobs + 1>;

// The pots' positions for the knobs as the player turns them: rotations 0..1 (the model's
// tapers), and the guitar's volume knob (an audio pot).
Positions positionsFor(const FuzzModel& model, const std::array<double, kMaxKnobs>& rotations, double guitarVolume);

class Fuzz {
public:
    // Starts at the circuit's DC operating point with the pots where setPositions() put them
    // (before the first prepare, or for the same model), or else at the model's starting
    // rotations and the guitar at full volume.
    void prepare(const FuzzModel& model, double sampleRate, const FuzzConfig& config = {});

    // positionsFor() these (the guitar volume has no effect with Source::Line). Needs prepare().
    void setControls(const std::array<double, kMaxKnobs>& rotations, double guitarVolume);
    // The pots' positions directly (the SPICE references sweep these). One matrix update.
    void setPositions(const Positions& t);
    const Positions& positions() const { return pos; }

    double process(double vin);

    const FuzzModel& model() const { return *model_; }
    const DKCircuit& circuit() const { return dk; }
    // The model's probes at the DC operating point prepare() found.
    const std::array<BiasPoint, kMaxProbes>& bias() const { return bias_; }

private:
    const FuzzModel* model_ = nullptr;
    DKCircuit dk;
    std::array<Pot, kMaxKnobs + 1> pots{};
    std::array<double, kMaxKnobs + 1> potOhms{};
    Positions pos{};
    bool positionsSet = false, prepared = false;
    bool useComp = false;
    DiCompensation comp;
    std::array<BiasPoint, kMaxProbes> bias_{};
};

}  // namespace fuzz
