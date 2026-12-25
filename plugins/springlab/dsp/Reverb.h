// Runs any spring reverb model: guitar (or line) source -> the model's circuit, the pan's coils in
// it and its springs between them (reverb::Tank) -> amp input.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's
// state into the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <array>

#include "DKCircuit.h"
#include "ReverbModel.h"
#include "Source.h"
#include "Tank.h"

namespace reverb {

using ReverbConfig = EngineConfig<PartValues>;

// Pot positions t (0..1, see pedal::Pot) of the model's knobs, by role.
using Positions = std::array<double, kMaxKnobs>;

// The pots' positions for the knobs as the player turns them: rotations 0..1 (the model's tapers).
Positions positionsFor(const ReverbModel& model, const std::array<double, kMaxKnobs>& rotations);

class Reverb {
public:
    // Starts at the circuit's DC operating point, the springs at rest, with the pots where
    // setPositions() put them (before the first prepare, or for the same model), or else at the
    // model's starting rotations, and the pan setPan() chose (the first, by default).
    void prepare(const ReverbModel& model, double sampleRate, const ReverbConfig& config = {});

    void setControls(const std::array<double, kMaxKnobs>& rotations);  // positionsFor() these; needs prepare()
    // The pots' positions directly (the SPICE references sweep these). One matrix update.
    void setPositions(const Positions& t);
    // The pan, one of reverb::pans(). Its springs start at rest; the coils are the model's.
    void setPan(int index);
    // Kicks the pan (Tank::kick).
    void kick(double strength) { tank.kick(strength); }

    double process(double vin);
    // The circuit alone, for the checks against SPICE: the pan's coils in it, its springs still,
    // and `emf` volts induced in the output coil.
    double processCircuit(double vin, double emf);

    // The input coil's current at the last sample (A).
    double sendAmps() const { return amps; }
    // The same in ampere-turns, what the pans are rated by (kRatedAmpereTurns).
    double sendAmpereTurns() const { return amps * model_->input.turns; }
    // The voltage the pan returns to the recovery stage, at the last sample (V).
    double returnVolts() const { return returned; }

    const DKCircuit& circuit() const { return dk; }
    // The model's probes (ReverbCircuit::probes) at the DC operating point prepare() found.
    const std::array<BiasPoint, kMaxProbes>& bias() const { return bias_; }

private:
    const ReverbModel* model_ = nullptr;
    PartValues parts{};
    DKCircuit dk;
    std::array<Pot, kMaxKnobs> pots{};
    Positions pos{};
    bool positionsSet = false, prepared = false;
    InputStage input;
    Tank tank;
    int pan = 0;
    double amps = 0.0, volts = 0.0;  // into the pan; what its springs induce
    double returned = 0.0;
    double sendOhms = 1.0;
    std::array<BiasPoint, kMaxProbes> bias_{};
};

}  // namespace reverb
