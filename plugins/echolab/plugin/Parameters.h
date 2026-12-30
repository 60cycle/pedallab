// EchoLab's parameters: those every lab has (LabParameters.h), the pedal's knobs and its Mode
// switch, and the footswitch.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The pedal's knobs and its Mode switch are parameters by role (EchoModel::knobs order, the
// switch up or down), so automation keeps its meaning across models: the editor shows each
// model's own names for them.
#pragma once

#include <array>

#include "EchoModel.h"
#include "LabParameters.h"

namespace params {

namespace id {
inline constexpr const char* time = "time";        // knob 0: the delay, longest at 10 (on the DM-2, the other way round)
inline constexpr const char* repeats = "repeats";  // knob 1: how much of each repeat goes round again
inline constexpr const char* mix = "mix";          // knob 2: the repeats' level, or the blend of them and the dry sound
inline constexpr const char* gain = "gain";        // knob 3: the pedal's input gain, on models that have one
inline constexpr const char* depth = "depth";      // knob 4: how far the LFO sweeps the delay, on models that have one
inline constexpr const char* mode = "mode";        // the Mode switch: up / down (chorus / vibrato)
inline constexpr const char* echoOn = "echoon";
}  // namespace id

// The knobs' parameter IDs, in EchoModel::knobs order.
inline constexpr std::array<const char*, echo::kMaxKnobs> knobIds{id::time, id::repeats, id::mix, id::gain, id::depth};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

}  // namespace params
