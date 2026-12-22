// CompLab's parameters: those every lab has (LabParameters.h), the pedal's knobs and the footswitch.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The pedal's knobs are parameters by role (CompModel::knobs order), so automation keeps its
// meaning across models: the editor shows each model's own names for them.
#pragma once

#include <array>

#include "CompModel.h"
#include "LabParameters.h"

namespace params {

namespace id {
inline constexpr const char* volume = "volume";    // knob 0: the output level (Output, Level, Volume)
inline constexpr const char* sustain = "sustain";  // knob 1: how much it compresses (Sensitivity, Sustain)
inline constexpr const char* eq = "eq";            // knob 2: the tone (the Diamond's tilt EQ)
inline constexpr const char* compOn = "compon";
}  // namespace id

// The knobs' parameter IDs, in CompModel::knobs order.
inline constexpr std::array<const char*, comp::kMaxKnobs> knobIds{id::volume, id::sustain, id::eq};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

}  // namespace params
