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
// The expression pedal (PedalSetup.h), in the labs that have one.
inline constexpr const char* pedal = "pedal";
inline constexpr const char* expression = "expression";
inline constexpr const char* rangeLow = "rangelow";
inline constexpr const char* rangeHigh = "rangehigh";
inline constexpr const char* autoRange = "autorange";
inline constexpr const char* invert = "invert";
inline constexpr const char* midiChannel = "midichannel";
inline constexpr const char* midiCc = "midicc";
inline constexpr const char* pedalConnected = "pedalconnected";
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

// The expression pedal (PedalSetup.h). Pedal: where it is, heel 0 to toe 1, from the screen or
// automation, in a lab whose pedal is no knob (WahLab's wah); it starts at `rest`.
std::unique_ptr<juce::AudioParameterFloat> pedalParameter(float rest);
// Expression: for the host's MIDI learn (map an expression pedal here). Auto range and Learn
// calibrate it, so pedals that only send part of their range still sweep fully.
std::unique_ptr<juce::AudioParameterFloat> expressionParameter();
// Its setup, in this order: range low and high, auto range, invert, MIDI channel and CC, connected
// (off: MIDI and Expression move nothing). Saved with the project; filled in automatically or by
// Learn.
void addPedalSetup(juce::AudioProcessorValueTreeState::ParameterLayout& layout);
// What goes with the player's rig, not a sound: Expression and the setup.
juce::StringArray pedalSetupIds();

// Sets a parameter as one gesture, telling the host (message thread).
void set(juce::AudioProcessorValueTreeState& apvts, const char* id, float value);

}  // namespace params
