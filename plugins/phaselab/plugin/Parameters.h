// PhaseLab's parameters: those every lab has (LabParameters.h), the pedal's knobs and its Mode
// switch, the footswitch, and the speed pedal's setup (an expression pedal that is the SPEED knob).
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The pedal's knobs and its Mode switch are parameters by role (PhaseModel::knobs order, the
// switch up or down), so automation keeps its meaning across models: the editor shows each
// model's own names for them.
#pragma once

#include <array>

#include "LabParameters.h"
#include "PhaseModel.h"

namespace params {

namespace id {
inline constexpr const char* speed = "speed";  // knob 0: the sweep's rate
inline constexpr const char* depth = "depth";  // knob 1: how far it sweeps, on models that have one
inline constexpr const char* mode = "mode";    // the Mode switch: up / down (the Phase 90's Script / Block)
inline constexpr const char* phaseOn = "phaseon";
}  // namespace id

// The knobs' parameter IDs, in PhaseModel::knobs order.
inline constexpr std::array<const char*, phase::kMaxKnobs> knobIds{id::speed, id::depth};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

}  // namespace params
