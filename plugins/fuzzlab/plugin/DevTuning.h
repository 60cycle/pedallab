// The Guts panel's engine side, for dialing a model in by ear (see DevPanel): the current
// model's part values (transistor gain, leakage and speed, the resistors builders select on
// test), kept in the plugin state per model and saved with the project, and the DC bias they
// give. The processor rebuilds the circuit once the values stop changing.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>

#include "Fuzz.h"

// What the Guts panel changed: NaN where the model's own value holds.
struct DevTweaks {
    static constexpr double kModel = NAN;  // not changed: the model's own value
    std::array<double, fuzz::kMaxParts> parts{kModel, kModel, kModel, kModel, kModel, kModel};
    bool any() const;
};

class DevTuning : private juce::Timer {
public:
    // `state`: the plugin state the tweaks live in (a "dev" child, one node per model id).
    explicit DevTuning(juce::ValueTree& state);
    ~DevTuning() override { stopTimer(); }

    // Set by the processor.
    std::function<void()> onPartsSettled;  // part values stopped changing: rebuild the circuit
    std::function<void()> onStateChanged;  // the tweaks in the plugin state changed

    // All on the message thread.
    void setModel(const fuzz::FuzzModel& model);  // the model the tweaks are for; measures its bias
    const fuzz::FuzzModel& model() const { return *model_; }
    DevTweaks tweaks() const;
    void setTweaks(const DevTweaks& t);  // applies once the values stop changing for a moment
    fuzz::PartValues parts() const;      // in effect (the model's where not changed)
    void measure();                      // the bias readout for the parts in effect

    // The probes' DC voltages for parts(); `biasValid` false if the circuit found none.
    const std::array<fuzz::BiasPoint, fuzz::kMaxProbes>& bias() const { return bias_; }
    bool biasValid() const { return biasValid_; }
    juce::String summary() const;  // the values in effect, as text to paste back

private:
    void timerCallback() override;

    juce::ValueTree& state;
    const fuzz::FuzzModel* model_;
    std::array<fuzz::BiasPoint, fuzz::kMaxProbes> bias_{};
    bool biasValid_ = false;
};
