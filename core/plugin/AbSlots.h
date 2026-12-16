// A lab's A/B slots, what its top bar flips between (TopBar.h): two, 0 = A and 1 = B. The one
// playing is the lab's parameters, the other a sound (Sounds.h) kept in the state (an "ab" child,
// saved with the project): flipping keeps what plays in its slot and puts the other's in place.
// Each slot knows the preset it came from, and whether it differs from it now (edited).
//
// Message thread only.
#pragma once

#include <juce_data_structures/juce_data_structures.h>

class LabProcessor;
class Sounds;

class AbSlots {
public:
    AbSlots(LabProcessor& lab, Sounds& sounds);

    struct Slot {
        juce::String name;  // the preset it came from; empty for none
        bool user = false;
        juce::String model;
        bool edited = false;  // differs from that preset (or it was deleted)
    };

    static juce::String letter(int index) { return index == 0 ? "A" : "B"; }

    int active() const;
    Slot slot(int index) const;
    void select(int index);  // that slot plays: what plays now is kept in the other
    void copyToOther();      // the slot playing into the other one

    // The slot playing came from this preset (a name, yours or not, and its sound): what it is
    // compared with. The Presets library tells it (Presets.h), and the host to save the project.
    void play(const juce::String& name, bool user, const juce::ValueTree& sound);
    juce::ValueTree playingPreset() const;  // that sound; invalid: none, or deleted
    // A preset of yours renamed or deleted: the slots that came from it follow.
    void renamed(const juce::String& from, const juce::String& to);
    void removed(const juce::String& name);

private:
    juce::ValueTree abTree() const;  // the "ab" child of the lab's state, made if missing
    juce::ValueTree slotTree(int index) const;
    static void setPreset(juce::ValueTree slot, const juce::String& name, bool user, const juce::ValueTree& sound);

    LabProcessor& lab;
    Sounds& sounds;
};
