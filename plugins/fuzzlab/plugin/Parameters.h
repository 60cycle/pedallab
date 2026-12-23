// FuzzLab's parameters: those every lab has (LabParameters.h), the pedal's knobs, the guitar's
// volume knob in front of it, the footswitch, and the volume pedal's setup (an expression pedal
// that is the guitar's volume knob).
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The pedal's knobs are parameters by role (FuzzModel::knobs order), so automation keeps its
// meaning across models: the editor shows each model's own names for them.
#pragma once

#include <array>

#include "FuzzModel.h"
#include "LabParameters.h"

namespace params {

namespace id {
inline constexpr const char* volume = "volume";        // knob 0: the output level (Volume, Level)
inline constexpr const char* fuzz = "fuzz";            // knob 1: the gain (Fuzz, Attack, Sustain)
inline constexpr const char* tone = "tone";            // knob 2: the tone, on models that have one
inline constexpr const char* guitarVolume = "guitarvol";
inline constexpr const char* fuzzOn = "fuzzon";
}  // namespace id

// The knobs' parameter IDs, in FuzzModel::knobs order.
inline constexpr std::array<const char*, fuzz::kMaxKnobs> knobIds{id::volume, id::fuzz, id::tone};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

}  // namespace params
