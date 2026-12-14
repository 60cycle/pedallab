// The plugin's parameters: the layout (IDs, names, ranges, value text), their IDs as constants,
// and lock-free access to their values for the audio thread.
//
// IDs, names and the order are what hosts automate and projects save: never change them.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

#include "Source.h"

namespace params {

namespace id {
inline constexpr const char* pedal = "pedal";
inline constexpr const char* expression = "expression";
inline constexpr const char* source = "source";
inline constexpr const char* drive = "input";  // shown as "Drive"; the ID stays "input"
inline constexpr const char* output = "output";
inline constexpr const char* quality = "quality";
inline constexpr const char* response = "response";
inline constexpr const char* q = "q";
inline constexpr const char* range = "range";
inline constexpr const char* contour = "contour";
inline constexpr const char* autoMode = "auto";
inline constexpr const char* sens = "sens";
inline constexpr const char* depth = "depth";
inline constexpr const char* attack = "attack";
inline constexpr const char* release = "release";
inline constexpr const char* rate = "rate";
inline constexpr const char* wahOn = "wahon";
inline constexpr const char* boost = "boost";
inline constexpr const char* boostDb = "boostdb";
inline constexpr const char* rangeLow = "rangelow";
inline constexpr const char* rangeHigh = "rangehigh";
inline constexpr const char* autoRange = "autorange";
inline constexpr const char* invert = "invert";
inline constexpr const char* midiChannel = "midichannel";
inline constexpr const char* midiCc = "midicc";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Every parameter's value, bound once.
struct Values {
    explicit Values(juce::AudioProcessorValueTreeState& apvts);
    std::atomic<float>* pedal;
    std::atomic<float>* expression;
    std::atomic<float>* source;
    std::atomic<float>* drive;
    std::atomic<float>* output;
    std::atomic<float>* quality;
    std::atomic<float>* response;
    std::atomic<float>* q;
    std::atomic<float>* range;
    std::atomic<float>* contour;
    std::atomic<float>* autoMode;
    std::atomic<float>* sens;
    std::atomic<float>* depth;
    std::atomic<float>* attack;
    std::atomic<float>* release;
    std::atomic<float>* rate;
    std::atomic<float>* wahOn;
    std::atomic<float>* boost;
    std::atomic<float>* boostDb;
    std::atomic<float>* rangeLow;
    std::atomic<float>* rangeHigh;
    std::atomic<float>* autoRange;
    std::atomic<float>* invert;
    std::atomic<float>* midiChannel;
    std::atomic<float>* midiCc;
};

// A bool parameter, or a two-way choice, is on.
inline bool isOn(const std::atomic<float>* value) { return value->load() > 0.5f; }

// The Source parameter's choice as the engine's source.
pedal::Source toSource(int choice);

// Sets a parameter as one gesture, telling the host (message thread).
void set(juce::AudioProcessorValueTreeState& apvts, const char* id, float value);

}  // namespace params
