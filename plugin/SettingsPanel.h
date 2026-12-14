// Setup that rarely changes, in a callout from the gear: the expression pedal (Learn, Invert,
// Reset, and what it is listening to), quality and CPU, and the dev panel's button.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

#include "PluginProcessor.h"

namespace ui {

class SettingsPanel : public juce::Component, private juce::Timer {
public:
    explicit SettingsPanel(WahLabProcessor& p);
    ~SettingsPanel() override;
    std::function<void()> onDev;  // the Dev panel button
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    WahLabProcessor& processor;
    juce::Label title, rangeStatus, midiStatus, qualityLabel, cpuLabel;
    juce::TextButton learnButton{"Learn"}, invertButton{"Invert"}, resetButton{"Reset"}, devButton{"Dev panel"};
    juce::ComboBox quality;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> qualityAtt;
    int learnFailedTicks = 0;
    int cpuTicks = 0;
};

}  // namespace ui
