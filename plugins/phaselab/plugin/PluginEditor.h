// PhaseLab's editor: the phaser pedal's photo (PedalEditor). SPEED and DEPTH are knobs on the
// pedal, the Mode switch beside the MODEL knob, its positions named by the model (printed
// here, over the art). The display shows the model, the sweep as it moves, and the levels.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

#include "PedalEditor.h"
#include "PluginProcessor.h"
#include "QualitySettings.h"

class PhaseLabEditor : public ui::PedalEditor {
public:
    explicit PhaseLabEditor(PhaseLabProcessor&);
    // The gear's callout (its Guts button not connected) and the Guts panel, also for editorshot.
    static std::unique_ptr<ui::SettingsCallout> createSettingsCallout(PhaseLabProcessor& p);
    static std::unique_ptr<juce::Component> createGutsPanel(PhaseLabProcessor& p);

private:
    // The display's rows, in layout units: the model (or a control being turned), the sweep,
    // the level meters.
    struct DisplayRows {
        juce::Rectangle<float> top, sweep, in, out;
    };

    int modelIndex() const override { return proc.modelIndex(); }
    void chooseModel(int index) override { proc.setModel(index); }
    void paintDisplay(juce::Graphics& g) override;
    void paintOverArt(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createSettings() override;
    std::unique_ptr<juce::Component> createGuts() override;
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    void modelChanged() override;
    void update() override;

    DisplayRows displayRows() const;
    juce::String modeName(int position) const;  // the model's name for it, or UP / DOWN

    PhaseLabProcessor& proc;
    std::atomic<float>* phaseOn;

    // What the display shows, to repaint only on change.
    bool shownOn = true;
    float shownSweep = -1.0f;
    juce::String shownRate;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseLabEditor)
};
