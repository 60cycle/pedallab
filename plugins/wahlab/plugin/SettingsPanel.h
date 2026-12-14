// Setup that rarely changes, in a callout from the gear: the expression pedal (Learn, Invert,
// Reset, and what it is listening to), quality and CPU, and the Guts panel's button.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

#include "PluginProcessor.h"
#include "QualitySettings.h"

namespace ui {

class SettingsPanel : public juce::Component, private juce::Timer {
public:
    explicit SettingsPanel(WahLabProcessor& p);
    std::function<void()> onGuts;  // the Guts button
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    WahLabProcessor& processor;
    juce::Label title, rangeStatus, midiStatus;
    juce::TextButton learnButton{"Learn"}, invertButton{"Invert"}, resetButton{"Reset"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAtt;
    QualitySettings qualitySettings;
    int learnFailedTicks = 0;
};

}  // namespace ui
