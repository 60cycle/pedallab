// What every lab's settings callout (the gear) has: Quality, how fast the circuit runs, with the
// CPU load next to it, and the Guts button. It holds the CPU meter on while it is open.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

#include "CpuMeter.h"

namespace ui {

class QualitySettings : public juce::Component, private juce::Timer {
public:
    // `quality`: the Quality parameter's ID. `gutsTip`: what the lab's Guts panel holds.
    QualitySettings(juce::AudioProcessorValueTreeState& apvts, const juce::String& quality, CpuMeter& cpu,
                    const juce::String& gutsTip);
    ~QualitySettings() override;
    std::function<void()> onGuts;  // after the callout closed
    static constexpr int kHeight = 88;
    void resized() override;

private:
    void timerCallback() override;
    CpuMeter& cpu;
    juce::Label qualityLabel, cpuLabel;
    juce::ComboBox quality;
    juce::TextButton gutsButton{"Guts"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> qualityAtt;
};

// The gear's callout for a lab whose settings are QualitySettings alone (WahLab's also has its
// expression pedal there).
class SettingsCallout : public juce::Component {
public:
    SettingsCallout(juce::AudioProcessorValueTreeState& apvts, const juce::String& quality, CpuMeter& cpu,
                    const juce::String& gutsTip)
        : settings(apvts, quality, cpu, gutsTip) {
        addAndMakeVisible(settings);
        setSize(300, QualitySettings::kHeight + 20);
    }
    QualitySettings settings;  // settings.onGuts: the Guts button
    void paint(juce::Graphics& g) override;
    void resized() override { settings.setBounds(getLocalBounds().reduced(14, 10)); }
};

}  // namespace ui
