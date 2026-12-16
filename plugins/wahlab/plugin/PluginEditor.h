// WahLab's editor: the photo of one wide wah casting (PedalEditor), its rocker the pedal. The
// display above the rocker is Overlays.h's.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "Overlays.h"
#include "PedalEditor.h"
#include "PluginProcessor.h"

class WahLabEditor : public ui::PedalEditor {
public:
    explicit WahLabEditor(WahLabProcessor&);

private:
    int modelIndex() const override;
    void chooseModel(int index) override;
    void paintDisplay(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createSettingsTop() override;
    std::unique_ptr<juce::Component> createGuts() override;
    void modelChanged() override;
    void update() override;
    void layOut() override;
    ui::DisplayState displayState();

    WahLabProcessor& processor;
    ui::HiddenSlider pedal;
    ui::HiddenSlider extraKnob;  // the model's extra knob (WahModel::knobName), a row on the display
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pedalAtt, extraKnobAtt;

    // What the display shows, to repaint only on change.
    double shownPeak = -1.0;
    bool shownWahOn = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabEditor)
};
