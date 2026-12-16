// The expression pedal as a lab uses it (WahLab's wah, PhaseLab's speed): PedalInput fed from the
// Pedal (or the knob it is) and Expression parameters and from MIDI, and its setup (channel, controller, range,
// invert) kept in parameters, so it is saved with the project. Learn and Reset change that setup;
// the settings panel shows its status (ExpressionSettings.h). The setup last made with Learn,
// Invert or Reset in any lab is also kept in ExpressionPedal.settings (the 60 Cycle folder): a new
// instance of any lab starts from it, a project restores its own. The lab's layout has the
// parameters (LabParameters.h: pedalParameter, expressionParameter, addPedalSetup).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

#include "LabParameters.h"
#include "PedalInput.h"

class PedalSetup : private juce::AsyncUpdater {
public:
    // `knob`: the knob the pedal is (PhaseLab's Speed): the MIDI pedal and the Expression parameter
    // turn it, as the screen's treadle does. Without one, the pedal is the Pedal parameter, which
    // only the screen and automation move (WahLab's wah).
    explicit PedalSetup(juce::AudioProcessorValueTreeState& apvts, const char* knob = nullptr);

    // ---- audio thread ----
    // The pedal position for this block (0 = heel): the input that moved last. The knob the pedal
    // is, if any, turns to it.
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
    // The setup last remembered, if any. An LV2 host then hears of it from the message thread
    // (handleAsyncUpdate): it takes the parameters' first values from the plugin's description,
    // their defaults, and learns only of the changes made once the plugin is up. A VST3 or AU host
    // asks the plugin.
    void recall();
    void handleAsyncUpdate() override;

    juce::AudioProcessorValueTreeState& apvts;
    struct Values {
        Values(juce::AudioProcessorValueTreeState& apvts, const char* position);
        std::atomic<float>*pedal, *expression, *rangeLow, *rangeHigh, *autoRange, *invert, *midiChannel, *midiCc;
    } values;
    juce::RangedAudioParameter* const knob;  // the knob the pedal is, or nullptr
    PedalInput input;
    float lastParamPedal = -1.0f, lastExpression = 0.0f;  // audio thread: only real moves count
    std::atomic<bool> restored{false};
};
