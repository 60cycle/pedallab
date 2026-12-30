// EchoLab's editor: the echo pedal's photo (PedalEditor). A model's own knobs and Mode switch are
// on it (those a model has not are taped over). Behind the window a lamp for each of eight repeats
// lights as that repeat comes out, as bright as it is loud: a note runs along them at the speed TIME
// sets, and as far as REPEATS lets it. The display shows the model, the delay in milliseconds as the
// LFO moves it, and the levels.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PedalEditor.h"
#include "PluginProcessor.h"

class EchoLabEditor : public ui::PedalEditor {
public:
    explicit EchoLabEditor(EchoLabProcessor&);

private:
    void paintDisplay(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createGuts() override;
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    void update() override;

    EchoLabProcessor& proc;

    // What the display shows, to repaint only on change.
    float shownPosition = -1.0f;
    juce::String shownDelay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EchoLabEditor)
};
