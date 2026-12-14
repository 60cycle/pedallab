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

}  // namespace ui
