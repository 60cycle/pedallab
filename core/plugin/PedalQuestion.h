// The first-open question, in a callout from the gear: is there an expression pedal? Asked when a
// new instance's window opens, until the project has an answer (PedalSetup::answered), so it also
// shows where the pedal's setup lives. One page that listens from the moment it opens (Learn):
// moving the pedal is the answer. The pedal shows on the same glass as in the settings
// (PedalGlass.h), Invert beside it; Done keeps it once it has moved. No pedal says no: the pedal
// is disconnected (PedalSetup::chooseNoPedal). Closed unanswered (Escape, a click outside), Learn
// stops and nothing changes: it asks again next time.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

#include "PedalGlass.h"
#include "PedalSetup.h"

namespace ui {

class PedalQuestion : public juce::Component, private juce::Timer {
public:
    // `body`: what the lab says the pedal would be ("Move your expression pedal: it becomes the
    // SPEED knob, slow at the heel, full at the toe.").
    PedalQuestion(PedalSetup& pedal, juce::AudioProcessorValueTreeState& apvts, const juce::String& labName,
                  const juce::String& body);
    ~PedalQuestion() override;
    // Answered: the callout closes after it (the lab's editor shows what happened).
    std::function<void()> onNoPedal, onDone;

    void paint(juce::Graphics& g) override;

private:
    static constexpr int kWidth = 300, kPad = 16, kTop = 14;
    void timerCallback() override;
    void noPedal();
    void done();
    void close();
    juce::TextLayout dimText(const juce::String& text, float size) const;

    PedalSetup& pedal;
    const juce::String title, body;
    bool answered = false;
    PedalGlass glass;
    juce::TextButton noPedalButton{"No pedal"}, doneButton{"Done"};
    int glassY = 0, hintY = 0;
    juce::String hint;
};

}  // namespace ui
