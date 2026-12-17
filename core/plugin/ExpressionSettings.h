// The expression pedal's setup (PedalSetup.h), on top of the gear's callout (Settings.h), as its
// first card: `title` as the caption (Wah pedal, Speed pedal, Volume pedal), then Connected as a
// switch, the pedal on the same glass as the first-open question (PedalGlass.h: what it listens to,
// where it is, its range, Invert), and Learn (Done while it runs) and Reset along the card's bottom.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalGlass.h"
#include "PedalSetup.h"
#include "Settings.h"

namespace ui {

class ExpressionSettings : public juce::Component, private juce::Timer {
public:
    ExpressionSettings(PedalSetup& pedal, juce::AudioProcessorValueTreeState& apvts, const juce::String& title);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    static constexpr int kSwitchRow = 40, kButtonRow = 36;
    void timerCallback() override;
    juce::Rectangle<int> card() const;
    PedalSetup& pedal;
    juce::String title;
    Switch connectedButton{"Connected"};
    PedalGlass glass;
    CardButton learnButton{"Learn", true, false}, resetButton{"Reset", false, true};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> connectedAtt;
};

}  // namespace ui
