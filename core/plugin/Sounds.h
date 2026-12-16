// What a lab's presets and A/B slots hold (Presets.h, AbSlots.h): sounds.
//
// A sound is the model, the values of every parameter in it (LabProcessor: all but Quality, the
// setup and the footswitches) and the model's Guts values, as a "Preset" tree: properties name,
// lab, model, input (its SOURCE and DRIVE are in it), a "params" child with a property per
// parameter in its own units (a parameter left out is at its default), and a "guts" child with
// a node for the model holding every Guts value, its own too, so that a sound stays the same
// when a later version changes a model's own (keys as in the state's: PartTweaks, WahLab's
// WahGuts; a value left out is the model's own, as in a factory preset). The state keeps
// only the values that differ from the model's (LabProcessor::changedGuts). A preset file
// (.preset) is that tree as XML.
//
// Message thread only.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <utility>
#include <vector>

class LabProcessor;

// A factory preset as a lab lists it: its name, its model's id, and the values of the parameters
// it sets, in their own units (a choice's index, a switch 0 or 1); the rest of the sound at its
// defaults. No input: a factory preset keeps the player's SOURCE and DRIVE.
struct FactoryPreset {
    const char* name;
    const char* model;
    std::vector<std::pair<const char*, float>> values;
};

class Sounds {
public:
    explicit Sounds(LabProcessor& lab);

    // A sound's properties.
    inline static const juce::Identifier kName{"name"}, kModel{"model"}, kInput{"input"};

    juce::ValueTree factory(const FactoryPreset& preset) const;
    juce::ValueTree capture(bool withInput) const;  // what plays
    // Plays `sound`: its values, and its input if it holds one; its model and Guts values.
    void apply(const juce::ValueTree& sound);
    // The same settings as `preset`, but for the parameters that move while playing.
    bool same(const juce::ValueTree& sound, const juce::ValueTree& preset) const;
    // What plays is: same(capture(true), preset), without capturing it.
    bool playsLike(const juce::ValueTree& preset) const;

    // A preset file's sound, checked: for this lab, of a model it has, its Guts values numbers.
    // Invalid if it is none, with `error` saying why.
    juce::ValueTree read(const juce::String& xml, juce::String& error) const;
    juce::ValueTree readFile(const juce::File& file, juce::String& error) const;
    juce::Result write(const juce::ValueTree& sound, const juce::File& file) const;  // values to six digits

private:
    juce::Array<juce::RangedAudioParameter*> soundParameters() const;
    static bool isInput(const juce::String& paramId);
    juce::NamedValueSet gutsOf(const juce::ValueTree& sound) const;  // every value in effect
    // `preset`'s settings, compared with a sound's model, its parameters' values (0..1) and its
    // Guts values.
    template <typename ValueOf>
    bool sameAs(const juce::ValueTree& preset, const juce::String& model, ValueOf valueOf,
                const juce::NamedValueSet& guts) const;

    LabProcessor& lab;
};
