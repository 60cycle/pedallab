// Every lab's presets and A/B slots, what its top bar (TopBar.h) works on.
//
// A sound is the model, the values of every parameter in it (LabProcessor: all but Quality, the
// setup and the footswitches) and the model's Guts values, as a "Preset" tree: properties name,
// lab, model, input (its SOURCE and DRIVE are in it), a "params" child with a property per
// parameter in its own units (a parameter left out is at its default), and a "dev" child with
// a node for the model holding every Guts value, its own too, so that a sound stays the same
// when a later version changes a model's own (keys as in the state's: PartTweaks, WahLab's
// DevTuning; a value left out is the model's own, as in a factory preset). The state keeps
// only the values that differ from the model's (LabProcessor::changedGuts). A preset file
// (.preset) is that tree as XML.
//
// Presets: the lab's factory presets, in its order, then yours, files in a folder per lab
// (folder()), by name. A preset leaves the input alone unless it holds one (saving one asks).
//
// A/B: two slots; the one playing is the lab's parameters, the other a sound kept in the state
// (an "ab" child, saved with the project): flipping keeps what plays in its slot and puts the
// other's in place. Each slot knows the preset it came from, and whether it differs from it now
// (edited).
//
// Message thread only.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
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

class Presets {
public:
    explicit Presets(LabProcessor& lab);

    struct Preset {
        juce::String name;
        bool user = false;   // yours, or a factory preset
        juce::ValueTree sound;
        juce::File file;     // yours: where it is
    };

    // ---- the list

    const std::vector<Preset>& list() const { return all; }  // factory, then yours by name
    void rescan();                                          // reads your folder again
    juce::File folder() const;                              // where yours are
    static juce::File makerFolder();  // 60 Cycle's, where each lab's folder and what they share are
    // A settings file there, every instance's (`name`.settings): read fresh each time, as other
    // instances write it too, and saved only when asked (saveIfNeeded).
    static std::unique_ptr<juce::PropertiesFile> makerSettings(const juce::String& name);
    const Preset* find(const juce::String& name, bool user) const;
    int indexOf(const juce::String& name, bool user) const;  // in list(); -1 if none
    juce::String modelName(const juce::String& modelId) const;
    static constexpr const char* kExtension = ".preset";

    // ---- the slots: 0 = A, 1 = B

    int active() const;
    struct Slot {
        juce::String name;  // the preset it came from; empty for none
        bool user = false;
        juce::String model;
        bool edited = false;  // differs from that preset (or it was deleted)
    };
    Slot slot(int index) const;
    void select(int index);  // that slot plays: what plays now is kept in the other
    void copyToOther();      // the slot playing into the other one

    // ---- the slot playing and its preset

    void load(const Preset& preset);
    juce::Result saveAsNew(const juce::String& name, bool withInput);  // or over yours of that name
    bool canSave() const;  // the slot plays a preset of yours, changed
    juce::Result save();   // over that preset
    juce::Result rename(const juce::String& newName);
    juce::Result remove();  // to the bin
    juce::Result importFiles(const juce::Array<juce::File>& files, int& imported);  // .preset or .zip
    juce::Result exportCurrent(const juce::File& file) const;  // what plays, as a preset
    juce::Result exportYours(const juce::File& zip) const;
    // A name for a new preset of yours that none has: `base`, or numbered on from it ("Funk 2", "Funk 3").
    juce::String freeName(const juce::String& base) const;

private:
    juce::Array<juce::RangedAudioParameter*> soundParameters() const;
    static bool isInput(const juce::String& paramId);
    juce::ValueTree capture(bool withInput) const;  // what plays
    void apply(const juce::ValueTree& sound);
    bool same(const juce::ValueTree& sound, const juce::ValueTree& preset) const;
    juce::NamedValueSet gutsOf(const juce::ValueTree& sound) const;  // every value in effect
    juce::ValueTree readFile(const juce::File& file, juce::String& error) const;
    juce::ValueTree readXml(const juce::String& xml, juce::String& error) const;
    juce::Result write(const juce::ValueTree& sound, const juce::File& file) const;
    juce::ValueTree abTree() const;  // the "ab" child of the lab's state, made if missing
    juce::ValueTree slotTree(int index) const;
    void setPreset(juce::ValueTree slot, const juce::String& name, bool user, const juce::ValueTree& sound);
    void changed();  // the host should save the project

    LabProcessor& lab;
    std::vector<Preset> all;
    size_t numFactory = 0;
};
