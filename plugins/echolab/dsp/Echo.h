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
    // Its input pin's voltage at the last sample (0 for a chip there isn't).
    double chipIn(int k) const { return k < numChips_ ? lines[(size_t)chips[(size_t)k].in] : 0.0; }
    double chipRest(int k) const { return chips[(size_t)k].rest; }  // its output's with no signal

    // The signal on its way into the line, without what comes back from it, at the last sample
    // (V, about its rest): what the first repeat will be.
    double dryVolts() const { return lines[(size_t)dryLine] - dryRest; }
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
    // Every voltage a circuit's input source can hold, in one row (`lines`): the signal, the chips'
    // outputs, the circuits' outputs, the fixed voltages. An input is the number of its line: a sample
    // does not ask which kind it is, and the number holds in a copy of the engine.
    static constexpr int kSignalLine = 0, kChipLines = 1, kOutputLines = kChipLines + kMaxChips;
    static constexpr int kFixedLines = kOutputLines + kMaxCircuits * kMaxOutputs;
    static constexpr int kMaxLines = kFixedLines + kMaxCircuits * kMaxInputs;
    static int outputLines(int c) { return kOutputLines + c * kMaxOutputs; }  // the first of circuit c's
    struct Circuit {
        DKCircuit dk;
        int numInputs = 0, numOutputs = 0;
        std::array<int, kMaxInputs> inputs{};  // the line of each
        std::array<int, kMaxOutputs> nodes{};  // the node of each; -1: the rectifier's, which is not to ground
        Compander compander;
        int rectifier = -1;  // the line of its rectifier's voltage; -1: no compander here
    };
    struct Chip {  // or the tape
        BbdParams params;
        BucketBrigade line;
        TapeParams tapeParams;
        Tape tape;
        double headOhms = 0.0;  // of the record head's sense resistance; 0: a chip
        int in = -1;  // its input pin's line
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
    int numCircuits_ = 0, outLine = -1;
    std::array<double, kMaxLines> lines{};
    std::array<Chip, kMaxChips> chips;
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
    int guitarCircuit = -1, dryLine = -1;
    double dryRest = 0.0;
    std::array<Probe, kMaxProbes> probes{};
    int numProbes = 0;
    std::array<BiasPoint, kMaxProbes> bias_{};
};

}  // namespace echo
