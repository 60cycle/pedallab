// ReverbLab's parameters: those every lab has (LabParameters.h), the unit's knobs, its pan, the
// footswitch and the kick.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The unit's knobs are parameters by role (ReverbModel::knobs order), so automation keeps its
// meaning across models: the editor shows each model's own names for them.
#pragma once

#include <array>

#include "LabParameters.h"
#include "ReverbModel.h"

namespace params {

namespace id {
inline constexpr const char* dwell = "dwell";  // knob 0: how hard the pan is driven
inline constexpr const char* mix = "mix";      // knob 1: how much of the springs is mixed in (Mixer, Reverb)
inline constexpr const char* tone = "tone";    // knob 2: the springs' tone
inline constexpr const char* tank = "tank";    // the pan, one of reverb::pans() by its place there
inline constexpr const char* crash = "crash";  // on as the pan is kicked
inline constexpr const char* reverbOn = "reverbon";
}  // namespace id

// The knobs' parameter IDs, in ReverbModel::knobs order.
inline constexpr std::array<const char*, reverb::kMaxKnobs> knobIds{id::dwell, id::mix, id::tone};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

}  // namespace params
