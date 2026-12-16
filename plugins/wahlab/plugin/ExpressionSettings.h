// The expression pedal's setup, on top of the gear's callout (Settings.h): Learn, Invert, Reset,
// and what it is listening to.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PluginProcessor.h"

namespace ui {

class ExpressionSettings : public juce::Component, private juce::Timer {
public:
    explicit ExpressionSettings(WahLabProcessor& p);
    void resized() override;

private:
    void timerCallback() override;
    WahLabProcessor& processor;
    juce::Label title, rangeStatus, midiStatus;
    juce::TextButton learnButton{"Learn"}, invertButton{"Invert"}, resetButton{"Reset"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAtt;
    int learnFailedTicks = 0;
};

}  // namespace ui
