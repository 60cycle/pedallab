// Runs any analog echo model: guitar (or line) source -> the model's circuits, with its line between
// them, bucket-brigade chips (core/dsp/Bbd.h) or a tape (core/dsp/Tape.h) -> amp input; the chips'
// clock, turned by the TIME pot and swept by the model's LFO.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's state into
// the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <array>
#include <optional>

#include "EchoModel.h"
#include "Source.h"

namespace echo {

using EchoConfig = EngineConfig<PartValues>;

// Pot positions t (0..1, see pedal::Pot) of the model's knobs, by role.
using Positions = std::array<double, kMaxKnobs>;

// The pots' positions for the knobs as the player turns them: rotations 0..1 (the model's tapers).
Positions positionsFor(const EchoModel& model, const std::array<double, kMaxKnobs>& rotations);

class Echo {
public:
    // Starts at the circuits' DC operating points, the line silent, with the pots and the switch
    // where setPositions() and setMode() put them (before the first prepare, or for the same
    // model), or else at the model's starting rotations and the switch up.
    void prepare(const EchoModel& model, double sampleRate, const EchoConfig& config = {});

    void setControls(const std::array<double, kMaxKnobs>& rotations);  // positionsFor() these; needs prepare()
    // The pots' positions directly (the SPICE references sweep these). One matrix update.
    void setPositions(const Positions& t);
    void setMode(int position);  // the Mode switch: 0 up, 1 down

    double process(double vin);

    // For the checks against SPICE, which has no such line: the chips' outputs at these voltages
    // from now on, whatever goes into them. nullopt: the line's own again.
    void holdChips(std::optional<std::array<double, kMaxChips>> volts) { held = volts; }
    int numChips() const { return numChips_; }
    double chipIn(int k) const { return chipIns[(size_t)k]; }  // its input pin's voltage at the last sample
    double chipRest(int k) const { return chips[(size_t)k].rest; }  // its output's with no signal

    // The signal on its way into the line, without what comes back from it, at the last sample
    // (V, about its rest): what the first repeat will be.
    double dryVolts() const { return circuits[(size_t)guitarCircuit].y[(size_t)dryIndex] - dryRest; }
    // With the clock as it is now, or the slide.
    double delaySeconds() const { return model_->slide != nullptr ? chips[0].tape.delaySeconds() : seconds(hz); }
    // The delay the TIME pot gives: the clock at the middle of the LFO's swing.
    double centreDelaySeconds() const { return delayAt(pos[kTime]); }
    double longestDelaySeconds() const { return delayAt(1.0); }
    double fade() const { return model_->fade(pos[kRepeats]); }  // EchoModel::fade, REPEATS as it is
    // The LFO's voltage into the clock (0 without one).
    double sweepVolts() const { return sweepNow; }

    int numCircuits() const { return numCircuits_; }
    const DKCircuit& circuit(int c) const { return circuits[(size_t)c].dk; }
    const DKCircuit& lfoCircuit() const { return lfo; }
    // Over the circuits, in the last sample.
    int lastIterations() const;
    int lastFactorizations() const;
    bool lastFellBack() const;
    // The model's probes at the DC operating points prepare() found.
    const std::array<BiasPoint, kMaxProbes>& bias() const { return bias_; }

private:
    class Builder;  // the EchoPath a model builds
    static constexpr int kMaxInputs = 8, kMaxOutputs = 6;
    // What a circuit's input source holds: the signal, a fixed voltage, a node of an earlier
    // circuit (circuit `from`'s output `output`, node `node` there), a chip's output.
    struct Feed {
        enum Kind : unsigned char { kSignal, kFixed, kLink, kChip } kind = kFixed;
        int from = 0, output = 0, node = 0;
        double volts = 0.0;
    };
    struct Circuit {
        DKCircuit dk;
        int numInputs = 0;
        std::array<Feed, kMaxInputs> feeds{};
        std::array<double, kMaxInputs> u{};
        std::array<double, kMaxOutputs> y{};
        Compander compander;
        int rectifier = -1;  // the output that is its rectifier's voltage; -1: no compander here
    };
    struct Chip {  // or the tape
        BbdParams params;
        BucketBrigade line;
        TapeParams tapeParams;
        Tape tape;
        double headOhms = 0.0;  // of the record head's sense resistance; 0: a chip
        int circuit = 0, output = -1, node = -1;  // its input pin
        double rest = 0.0;
        bool placed = false;  // its output is in a circuit
    };
    struct KnobPot {
        int circuit = -1;
        Pot pot;
    };

    void build(const PartValues& parts, Source source);
    void settle(double fs);
    double seconds(double clockHz) const { return model_->stages / (2.0 * clockHz); }
    double delayAt(double t) const {
        return model_->slide != nullptr ? model_->slide(t, parts) : seconds(model_->clock(t, sweepMean, parts));
    }
    double chipVolts(int k) const {
        const Chip& c = chips[(size_t)k];
        return held ? (*held)[(size_t)k] : c.headOhms > 0.0 ? c.tape.output() : c.line.output();
    }
    void moveSlide();
    void setPotOf(int role);
    void setContacts();
    void sweep();

    const EchoModel* model_ = nullptr;
    PartValues parts{};
    std::array<Circuit, kMaxCircuits> circuits;
    int numCircuits_ = 0, outCircuit = -1, outNode = -1, outIndex = 0;
    std::array<Chip, kMaxChips> chips;
    std::array<double, kMaxChips> chipIns{};
    int numChips_ = 0;
    std::optional<std::array<double, kMaxChips>> held;
    std::array<KnobPot, kMaxKnobs> pots{};
    Positions pos{};
    int mode_ = 0;
    bool positionsSet = false, prepared = false;

    // The LFO, stepped every lfoEvery samples, the clock drawn straight between two steps.
    DKCircuit lfo;
    LfoCircuit lfoCircuit_;
    int lfoEvery = 1, lfoCount = 0;
    double lfoU[2] = {};
    double sweepNow = 0.0, sweepMean = 0.0;
    double fs = 96000.0, hz = 10e3, hzStep = 0.0;

    InputStage input;
    int guitarCircuit = -1, dryIndex = 0, dryNode = -1;
    double dryRest = 0.0;
    std::array<Probe, kMaxProbes> probes{};
    int numProbes = 0;
    std::array<BiasPoint, kMaxProbes> bias_{};
};

}  // namespace echo
