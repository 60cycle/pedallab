// ReverbLab's editor: the spring unit's photo (PedalEditor). A model's DWELL, TONE and MIX are
// knobs on it (a knob the model has not is taped over), TANK chooses the pan, and CRASH kicks it;
// the display shows the model, how hard the pan is driven, and the levels.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalEditor.h"
#include "PluginProcessor.h"

class ReverbLabEditor : public ui::PedalEditor {
public:
    explicit ReverbLabEditor(ReverbLabProcessor&);

private:
    void paintDisplay(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createGuts() override;
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    void update() override;

    ReverbLabProcessor& proc;
    float shownDrive = -100.0f;  // on the display, to repaint only on change

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ReverbLabEditor)
};
