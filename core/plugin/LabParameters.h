// The parameters every lab has: what feeds the pedal (Source), how hard (Drive), the level after
// it (Output) and how fast its circuit runs (Quality); a pedal's knob; reading them on the audio
// thread. A lab's Parameters.h adds its own and lays them all out (createLayout).
//
// IDs, names and the order are what hosts automate and projects save: never change them.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

#include "Source.h"

namespace params {

namespace id {
inline constexpr const char* source = "source";
inline constexpr const char* drive = "input";  // shown as "Drive"; the ID stays "input"
inline constexpr const char* output = "output";
inline constexpr const char* quality = "quality";
}  // namespace id

// A bool parameter, or a two-way choice, is on.
inline bool isOn(const std::atomic<float>* value) { return value->load() > 0.5f; }

// Source: a buffer (or line), or a vintage single coil or humbucker, whose response the engine
// undoes from a DI recording. Not automatable: it rebuilds the circuit.
std::unique_ptr<juce::AudioParameterChoice> sourceParameter();
pedal::Source toSource(int choice);  // the choice as the engine's source
const char* sourceName(int choice);  // as the display shows it: BUFFERED, SINGLE COIL, HUMBUCKER

// Drive: volts at digital full scale, 0 dB = 1 V (a hot single coil).
std::unique_ptr<juce::AudioParameterFloat> driveParameter(float minDb, float maxDb);
// Output: the level after the pedal.
std::unique_ptr<juce::AudioParameterFloat> outputParameter(float minDb, float maxDb);
// Quality: the circuit at 88-96 kHz (Normal) or 176-192 kHz (High; makeOversampling). Not
// automatable: it rebuilds the circuit.
std::unique_ptr<juce::AudioParameterChoice> qualityParameter(bool highByDefault);

// A knob on the pedal: its rotation 0..1, shown as 0..10 like the pedals' own knobs.
std::unique_ptr<juce::AudioParameterFloat> knobParameter(const char* paramId, const char* name, float rotation);

}  // namespace params
