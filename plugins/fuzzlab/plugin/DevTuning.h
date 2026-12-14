// The Guts panel's engine side, for dialing a model in by ear (ui::PartsPanel): the current
// model's part values (transistor gain, leakage and speed, the resistors builders select on
// test; PartTweaks keeps them in the plugin state per model) and the DC bias they give. The
// processor rebuilds the circuit once the values stop changing.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>

#include "Fuzz.h"
#include "PartTweaks.h"

class DevTuning {
public:
    // `state`: the plugin state the values live in.
    explicit DevTuning(juce::ValueTree& state);

    // Set by the processor.
    std::function<void()> onPartsSettled;  // part values stopped changing: rebuild the circuit

    // All on the message thread.
    void setModel(const fuzz::FuzzModel& model);  // the model the values are for; measures its bias
    const fuzz::FuzzModel& model() const { return *model_; }
    fuzz::PartValues parts() const { return tweaks.values<fuzz::kMaxParts>(); }  // in effect
    void measure();  // the bias readout for the parts in effect

    // The probes' DC voltages for parts(); `biasValid` false if the circuit found none.
    const std::array<fuzz::BiasPoint, fuzz::kMaxProbes>& bias() const { return bias_; }
    bool biasValid() const { return biasValid_; }
    juce::String biasText() const;  // the bias as the panel shows it

    PartTweaks tweaks;  // the values; its onStateChanged is the processor's

private:
    const fuzz::FuzzModel* model_;
    std::array<fuzz::BiasPoint, fuzz::kMaxProbes> bias_{};
    bool biasValid_ = false;
};
