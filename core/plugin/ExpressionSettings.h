// The expression pedal's setup (PedalSetup.h), on top of the gear's callout (Settings.h): Connected
// beside its title, the pedal on the same glass as the first-open question (PedalGlass.h: what it
// listens to, where it is, its range, Invert), then Learn (Done while it runs) and Reset. `title`
// says what the pedal moves (Wah pedal, Speed pedal, Volume pedal).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalGlass.h"
#include "PedalSetup.h"

namespace ui {

class ExpressionSettings : public juce::Component, private juce::Timer {
public:
    ExpressionSettings(PedalSetup& pedal, juce::AudioProcessorValueTreeState& apvts, const juce::String& title);
    void resized() override;

private:
    void timerCallback() override;
    PedalSetup& pedal;
    juce::Label title;
    juce::ToggleButton connectedButton{"Connected"};
    PedalGlass glass;
    juce::TextButton learnButton{"Learn"}, resetButton{"Reset"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> connectedAtt;
};

}  // namespace ui
