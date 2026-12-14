// A plain editor with every control, until FuzzLab has its pedal art (see TODO.md).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

#include "PluginProcessor.h"

class FuzzLabEditor : public juce::AudioProcessorEditor {
public:
    explicit FuzzLabEditor(FuzzLabProcessor&);
    ~FuzzLabEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob {
        juce::Slider slider{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };
    void addKnob(Knob& k, const char* paramId, const juce::String& name);
    void addChoice(juce::ComboBox& box, juce::Label& label, std::unique_ptr<ComboAttachment>& att, const char* paramId,
                   const juce::String& name);
    void showModel();  // the model's knobs: names, and which are there

    FuzzLabProcessor& proc;
    juce::ComboBox modelBox;
    juce::Label modelLabel;
    std::array<Knob, fuzz::kMaxKnobs> pedalKnobs;
    Knob guitarVolume, drive, output;
    juce::ComboBox sourceBox, qualityBox;
    juce::Label sourceLabel, qualityLabel;
    std::unique_ptr<ComboAttachment> sourceAttachment, qualityAttachment;
    juce::ToggleButton onButton{"Fuzz on"};
    std::unique_ptr<ButtonAttachment> onAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabEditor)
};
