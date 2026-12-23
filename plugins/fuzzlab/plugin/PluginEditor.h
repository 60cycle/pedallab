// FuzzLab's editor: the fuzz pedal's photo (PedalEditor). A model's VOLUME and FUZZ are knobs on
// the pedal; a third knob (the Big Muff's Tone) is a row on the display. A volume pedal (MIDI)
// turns the GUITAR knob; the gear's callout has its setup.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

#include "PedalEditor.h"
#include "PluginProcessor.h"

class FuzzLabEditor : public ui::PedalEditor {
public:
    explicit FuzzLabEditor(FuzzLabProcessor&);

private:
    void paintDisplay(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createSettingsTop() override;  // the volume pedal's setup
    std::unique_ptr<juce::Component> createGuts() override;
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    int knobVariant(const juce::String& id) const override;
    void modelChanged() override;
    void layOut() override;

    bool hasTone() const { return proc.model().numKnobs() > 2; }

    FuzzLabProcessor& proc;
    std::atomic<float>* source;
    ui::HiddenSlider* tone = nullptr;  // on the display's TONE row

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabEditor)
};
