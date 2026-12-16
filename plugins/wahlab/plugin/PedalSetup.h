// The expression pedal as the plugin uses it: PedalInput fed from the Pedal and Expression
// parameters and from MIDI, and its setup (channel, controller, range, invert) kept in
// parameters, so it is saved with the project. Learn and Reset change that setup; the settings
// panel shows its status. The setup last made with Learn, Invert or Reset in any WahLab is also
// kept in WahLabPedal.settings (the 60 Cycle folder): a new instance starts from it, a project
// restores its own.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

#include "Parameters.h"
#include "PedalInput.h"

class PedalSetup {
public:
    PedalSetup(juce::AudioProcessorValueTreeState& apvts, const params::Values& values);

    // ---- audio thread ----
    // The pedal position for this block (0 = heel): the input that moved last.
    double readBlock(const juce::MidiBuffer& midi);
    // The pedal input worked something out on its own (a controller adopted, the auto range
    // widened): call save() on the message thread.
    bool hasSomethingToSave() const;

    // ---- message thread ----
    void save();  // what the pedal input worked out, into the parameters
    // A saved state came back (a project loaded, or a new instance set up): its Pedal sets the
    // position, and its Expression counts only once it moves from there.
    void stateRestored() { restored.store(true); }
    bool isLearning() const { return input.learning.load(); }
    void startLearn() { input.startLearn(); }
    bool finishLearn();  // false if the pedal barely moved (settings unchanged)
    void reset();        // back to automatic: any controller, auto range
    void remember() const;  // the setup as it is now, for new instances (Invert calls it)
    juce::String rangeText() const;
    juce::String midiText() const;
    // The settings panel's two lines: what Learn has found so far while learning, otherwise
    // rangeText() and midiText().
    struct Status {
        juce::String range, midi;
    };
    Status status() const;

private:
    PedalSettings settings() const;
    void recall();  // the setup last remembered, if any

    juce::AudioProcessorValueTreeState& apvts;
    const params::Values& values;
    PedalInput input;
    float lastParamPedal = -1.0f, lastExpression = 0.0f;  // audio thread: only real moves count
    std::atomic<bool> restored{false};
};
