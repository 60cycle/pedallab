// CompLab's editor: the compressor pedal's photo (PedalEditor). A model's VOLUME and SUSTAIN are
// knobs on the pedal, EQ too (a knob the model has not is taped over); the display shows the model, how
// far it holds the gain down, and the levels.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalEditor.h"
#include "PluginProcessor.h"

class CompLabEditor : public ui::PedalEditor {
public:
    explicit CompLabEditor(CompLabProcessor&);

private:
    void paintDisplay(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createGuts() override;
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    void update() override;

    CompLabProcessor& proc;
    float shownReduction = 0.0f;  // on the display, to repaint only on change

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CompLabEditor)
};
