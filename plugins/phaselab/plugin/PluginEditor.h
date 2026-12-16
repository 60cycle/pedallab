// PhaseLab's editor: the phaser pedal's photo (PedalEditor). SPEED and DEPTH are knobs on the
// pedal, the Mode switch beside the MODEL knob, its positions named by the model (printed
// here, over the art). The display shows the model, the sweep as it moves, and the levels. The
// speed pedal's treadle beside it is the SPEED knob: either turns the other.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

#include "PedalEditor.h"
#include "PluginProcessor.h"

class PhaseLabEditor : public ui::PedalEditor {
public:
    explicit PhaseLabEditor(PhaseLabProcessor&);

private:
    void paintDisplay(juce::Graphics& g) override;
    void paintOverArt(juce::Graphics& g) override;
    std::unique_ptr<juce::Component> createGuts() override;
    std::unique_ptr<juce::Component> createSettingsTop() override;  // the speed pedal's setup
    void controlMoved(const juce::String& label, juce::RangedAudioParameter& param) override;
    bool controlAvailable(const juce::String& id) const override;
    void modelChanged() override;
    void update() override;

    juce::String modeName(int position) const;  // the model's name for it, or UP / DOWN

    PhaseLabProcessor& proc;
    std::atomic<float>* speed;  // the treadle's

    // What the display shows, to repaint only on change.
    float shownSweep = -1.0f;
    juce::String shownRate;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseLabEditor)
};
