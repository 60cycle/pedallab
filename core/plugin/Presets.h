// Every lab's presets, what its top bar (TopBar.h) works on: the lab's factory presets, in its
// order, then yours, files in a folder per lab (folder()), by name. A preset is a sound
// (Sounds.h); it leaves the input alone unless it holds one (saving one asks). The A/B slots
// (AbSlots.h, slots()) know the preset each came from: the library tells them when one is
// loaded, saved, renamed or deleted.
//
// Message thread only.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "AbSlots.h"
#include "Sounds.h"

class LabProcessor;

class Presets {
public:
    explicit Presets(LabProcessor& lab);
    Presets(const Presets&) = delete;  // its slots hold its sounds
    Presets& operator=(const Presets&) = delete;

    struct Preset {
        juce::String name;
        bool user = false;   // yours, or a factory preset
        juce::ValueTree sound;
        juce::File file;     // yours: where it is
    };

    // ---- the list

    const std::vector<Preset>& list() const { return all; }  // factory, then yours by name
    void rescan();                                          // reads your folder again
    juce::File folder() const;                              // where yours are (in makerFolder())
    const Preset* find(const juce::String& name, bool user) const;
    int indexOf(const juce::String& name, bool user) const;  // in list(); -1 if none
    // The preset of yours a slot came from; nullptr if it came from none of yours, or that one was
    // deleted.
    const Preset* yours(const AbSlots::Slot& slot) const;
    static constexpr const char* kExtension = ".preset";

    AbSlots& slots() { return ab; }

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
    // Where a preset of yours called `name` is written: its legal file name in folder(), or a
    // sibling of it if another file has that name. `keep`: a file of its own, which it may reuse.
    juce::File fileFor(const juce::String& name, const juce::File& keep = {}) const;

    LabProcessor& lab;
    Sounds sounds;
    AbSlots ab;
    std::vector<Preset> all;
    size_t numFactory = 0;
};
