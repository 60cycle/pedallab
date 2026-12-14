// The plugin's parameters: the layout (IDs, names, ranges, value text), their IDs as constants,
// and lock-free access to their values for the audio thread.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The pedal's knobs and its Mode switch are parameters by role (PhaseModel::knobs order, the
// switch up or down), so automation keeps its meaning across models: the editor shows each
// model's own names for them.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

#include "PhaseModel.h"
#include "Source.h"

namespace params {

namespace id {
inline constexpr const char* speed = "speed";  // knob 0: the sweep's rate
inline constexpr const char* depth = "depth";  // knob 1: how far it sweeps, on models that have one
inline constexpr const char* mode = "mode";    // the Mode switch: up / down (the Phase 90's Script / Block)
inline constexpr const char* source = "source";
inline constexpr const char* drive = "input";  // shown as "Drive", as in the other labs
inline constexpr const char* output = "output";
inline constexpr const char* quality = "quality";
inline constexpr const char* phaseOn = "phaseon";
}  // namespace id

// The knobs' parameter IDs, in PhaseModel::knobs order.
inline constexpr std::array<const char*, phase::kMaxKnobs> knobIds{id::speed, id::depth};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Every parameter's value, bound once.
struct Values {
    explicit Values(juce::AudioProcessorValueTreeState& apvts);
    std::array<std::atomic<float>*, phase::kMaxKnobs> knobs{};  // in knobIds order
    std::atomic<float>* mode;
    std::atomic<float>* source;
    std::atomic<float>* drive;
    std::atomic<float>* output;
    std::atomic<float>* quality;
    std::atomic<float>* phaseOn;
};

// A bool parameter, or a two-way choice, is on.
inline bool isOn(const std::atomic<float>* value) { return value->load() > 0.5f; }

// The Source parameter's choice as the engine's source.
pedal::Source toSource(int choice);

}  // namespace params
