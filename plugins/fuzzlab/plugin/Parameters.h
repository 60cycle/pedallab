// The plugin's parameters: the layout (IDs, names, ranges, value text), their IDs as constants,
// and lock-free access to their values for the audio thread.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
// The pedal's knobs are parameters by role (FuzzModel::knobs order), so automation keeps its
// meaning across models: the editor shows each model's own names for them.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

#include "FuzzModel.h"
#include "Source.h"

namespace params {

namespace id {
inline constexpr const char* volume = "volume";        // knob 0: the output level (Volume, Level)
inline constexpr const char* fuzz = "fuzz";            // knob 1: the gain (Fuzz, Attack, Sustain)
inline constexpr const char* tone = "tone";            // knob 2: the tone, on models that have one
inline constexpr const char* guitarVolume = "guitarvol";
inline constexpr const char* source = "source";
inline constexpr const char* drive = "input";  // shown as "Drive", as in WahLab
inline constexpr const char* output = "output";
inline constexpr const char* quality = "quality";
inline constexpr const char* fuzzOn = "fuzzon";
}  // namespace id

// The knobs' parameter IDs, in FuzzModel::knobs order.
inline constexpr std::array<const char*, fuzz::kMaxKnobs> knobIds{id::volume, id::fuzz, id::tone};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Every parameter's value, bound once.
struct Values {
    explicit Values(juce::AudioProcessorValueTreeState& apvts);
    std::array<std::atomic<float>*, fuzz::kMaxKnobs> knobs{};  // in knobIds order
    std::atomic<float>* guitarVolume;
    std::atomic<float>* source;
    std::atomic<float>* drive;
    std::atomic<float>* output;
    std::atomic<float>* quality;
    std::atomic<float>* fuzzOn;
};

// A bool parameter, or a two-way choice, is on.
inline bool isOn(const std::atomic<float>* value) { return value->load() > 0.5f; }

// The Source parameter's choice as the engine's source.
pedal::Source toSource(int choice);

}  // namespace params
