// FuzzLab's editor: the fuzz pedal's photo (PedalEditor). A model's VOLUME and FUZZ are knobs on
// the pedal; a third knob (the Big Muff's Tone) is a row on the display.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

#include "PedalEditor.h"
#include "QualitySettings.h"
#include "PluginProcessor.h"

class FuzzLabEditor : public ui::PedalEditor {
public:
    explicit FuzzLabEditor(FuzzLabProcessor&);
    // The gear's callout (its Guts button not connected) and the Guts panel, also for editorshot.
    static std::unique_ptr<ui::SettingsCallout> createSettingsCallout(FuzzLabProcessor& p);
    static std::unique_ptr<juce::Component> createGutsPanel(FuzzLabProcessor& p);

private:
    // The display's rows, in layout units: the model (or a control being turned), the model's
    // Tone if it has one, the level meters.
    struct DisplayRows {
        juce::Rectangle<float> top, tone, in, out;
    };

    int modelIndex() const override { return proc.modelIndex(); }
    void chooseModel(int index) override { proc.setModel(index); }
    void paintDisplay(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createSettings() override;
    std::unique_ptr<juce::Component> createGuts() override;
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    void modelChanged() override;
    void update() override;
    void layOut() override;

    bool hasTone() const { return proc.model().numKnobs() > 2; }
    DisplayRows displayRows() const;

    FuzzLabProcessor& proc;
    std::atomic<float>* fuzzOn;
    std::atomic<float>* source;
    ui::HiddenSlider tone;  // on the display's TONE row
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> toneAttachment;

    // What the display shows, to repaint only on change.
    bool shownOn = true;
    double shownTone = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabEditor)
};
