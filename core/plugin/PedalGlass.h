// The expression pedal on glass, the same in the first-open question (PedalQuestion.h) and the
// settings (ExpressionSettings.h): what it listens to, lit once known (CC 11 · CH 1, EXPRESSION;
// WAITING FOR YOUR PEDAL, DISCONNECTED), where the pedal is as a bar from heel to toe, its range
// under the bar (AUTO, LEARNED, or SEEN while Learn runs), and Invert beside it once there is a
// pedal to flip, amber while on.
// It follows the pedal as it moves (PedalSetup::shown).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalSetup.h"

namespace ui {

class PedalGlass : public juce::Component, private juce::Timer {
public:
    PedalGlass(PedalSetup& pedal, juce::AudioProcessorValueTreeState& apvts);
    static constexpr int kHeight = 84;
    // A line in place of the range for a few seconds (Learn barely moved).
    void note(const juce::String& line);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    // Invert: brass, amber while on.
    class Toggle : public juce::Button {
    public:
        Toggle();
        int widthNeeded() const;

    private:
        void paintButton(juce::Graphics& g, bool over, bool down) override;
    };

    void timerCallback() override;

    PedalSetup& pedal;
    PedalSetup::Shown shown;
    Toggle invert;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAtt;
    juce::String noteLine;
    int noteTicks = 0;
};

}  // namespace ui
