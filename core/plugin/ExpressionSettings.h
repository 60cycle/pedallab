// The expression pedal's setup (PedalSetup.h), on top of the gear's callout (Settings.h): Learn,
// Invert, Reset, and what it is listening to. `title` says what the pedal moves (Wah pedal,
// Speed pedal).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalSetup.h"

namespace ui {

class ExpressionSettings : public juce::Component, private juce::Timer {
public:
    ExpressionSettings(PedalSetup& pedal, juce::AudioProcessorValueTreeState& apvts, const juce::String& title);
    void resized() override;

private:
    void timerCallback() override;
    PedalSetup& pedal;
    juce::Label title, rangeStatus, midiStatus;
    juce::TextButton learnButton{"Learn"}, invertButton{"Invert"}, resetButton{"Reset"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAtt;
    int learnFailedTicks = 0;
};

}  // namespace ui
