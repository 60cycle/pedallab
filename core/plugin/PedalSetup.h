// The expression pedal as a lab uses it (WahLab's wah, PhaseLab's speed, FuzzLab's guitar volume):
// PedalInput fed from the Pedal (or the knob it is) and Expression parameters and from MIDI, and
// its setup (channel, controller, range, invert, connected) kept in parameters. The setup is the
// project's only, kept nowhere else: one pedal may drive instances on several tracks, or each
// track a pedal of its own, so a new instance starts automatic and connected. Learn and Reset
// change that setup; the settings panel shows its status (ExpressionSettings.h). Disconnected,
// MIDI and Expression move nothing: the screen's pedal and the knob still do. Until the project
// has an answer, the editor asks whether there is a pedal at all (PedalQuestion.h). The lab's
// layout has the parameters (LabParameters.h: pedalParameter, expressionParameter, addPedalSetup).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

#include "LabParameters.h"
#include "PedalInput.h"

class PedalSetup {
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
    bool isConnected() const { return params::isOn(values.connected); }
    void startLearn() { input.startLearn(); }
    bool finishLearn();  // false if the pedal barely moved (settings unchanged)
    void reset();        // back to automatic: any controller, auto range

    // The first-open question (PedalQuestion.h). Answered: by it, or by setting the pedal up in
    // the settings (Learn, Reset, Connected). Kept in the state, so with the project.
    bool answered() const;
    void markAnswered();
    void chooseNoPedal();        // the answer No pedal: Learn stops, the pedal is disconnected
    void stopLearn() { input.learning.store(false); }  // closed unanswered: nothing changes
    bool learnFound() const;     // Learn has a pedal: a controller that moved, or Expression

    // What the glass shows (PedalGlass.h). `what`: the pedal ("CC 11 · CH 1", "EXPRESSION"), lit
    // once known, else WAITING FOR YOUR PEDAL or DISCONNECTED. `position`: where it is, 0 heel..1
    // toe with Invert applied, -1 unknown (while learning: in the range Learn has seen). `range`:
    // "AUTO 10–97 %", "LEARNED 10–97 %", or while learning "SEEN 12–118 OF 127".
    struct Shown {
        juce::String what, range;
        bool lit = false;
        float position = -1.0f;
        bool operator==(const Shown&) const = default;
    };
    Shown shown() const;

private:
    PedalSettings settings() const;
    Shown learnShown() const;      // while learning
    juce::String source() const;   // what it listens to, empty while nothing is known

    juce::AudioProcessorValueTreeState& apvts;
    struct Values {
        Values(juce::AudioProcessorValueTreeState& apvts, const char* position);
        std::atomic<float>*pedal, *expression, *rangeLow, *rangeHigh, *autoRange, *invert, *midiChannel, *midiCc,
            *connected;
    } values;
    juce::RangedAudioParameter* const knob;  // the knob the pedal is, or nullptr
    PedalInput input;
    float lastParamPedal = -1.0f, lastExpression = 0.0f;  // audio thread: only real moves count
    std::atomic<bool> restored{false};
    std::atomic<float> lastPosition{-1.0f};  // the last block's, for the glass
};
