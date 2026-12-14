// The editor is a rendered top-down photo of the pedal (Art.h). A model's VOLUME and FUZZ are
// knobs on the pedal; a third knob (the Big Muff's Tone) is a row on the display. The background
// holds everything static, each moving part shows the frame for its control's value, and the
// display and the settings gear are drawn over it (Screen.h). The controls themselves draw
// nothing (Controls.h).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "Art.h"
#include "Controls.h"
#include "DevPanel.h"
#include "PluginProcessor.h"

class FuzzLabEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit FuzzLabEditor(FuzzLabProcessor&);
    ~FuzzLabEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    // A patch of the artwork showing one of its frames: the one for its control's state.
    struct Animated {
        const char* id = "";  // its layer in the manifest
        ui::Layer layer;
        std::function<int()> frameNow;
        int shown = -1;  // on screen now
    };
    struct Knob {  // a rendered knob on a parameter
        Animated art;
        ui::HiddenSlider slider;
        std::unique_ptr<SliderAttachment> attachment;
        juce::String label;  // as printed on the pedal
        int role = -1;       // the model's knob it is (FuzzModel::knobs), or -1
    };
    // The display's rows, in layout units: the model (or a control being turned), the model's
    // Tone if it has one (a control: the pedal has no knob for it), the level meters.
    struct DisplayRows {
        juce::Rectangle<float> top, tone, in, out;
    };

    void timerCallback() override;
    ui::Layer layerOf(const char* id) const;
    bool hasTone() const { return proc.model().numKnobs() > 2; }
    DisplayRows displayRows() const;
    void addKnob(const char* layerId, const char* param, const char* label, int role, const char* tooltip);
    void showModelMenu();
    void showSettings();
    void showDev();
    // shows a control's name and value on the display for a moment
    void showValue(const juce::String& label, const juce::String& value);
    juce::Rectangle<int> toScreen(juce::Rectangle<int> art) const;
    juce::Rectangle<float> glass() const;  // the display, in layout units
    void paintDisplay(juce::Graphics& g);

    FuzzLabProcessor& proc;
    std::atomic<float>* fuzzOn;
    juce::var layers;  // the art's manifest: where every patch is
    juce::Image background;
    juce::Point<int> artSize;
    float artScale = 1.0f;  // art pixels per layout unit
    juce::Rectangle<int> displayArt;
    float glassCorner = 0.0f;  // the glass's corner radius, in layout units
    std::vector<std::unique_ptr<Knob>> knobs;
    Animated modelArt, sourceArt, switchArt;
    std::vector<Animated*> animated;  // every patch, in drawing order

    ui::HiddenSlider model;
    ui::HiddenSlider tone;  // on the display's TONE row
    std::unique_ptr<SliderAttachment> toneAttachment;
    std::unique_ptr<ui::ThreeWayToggle> source;
    std::unique_ptr<ui::Footswitch> fuzzSwitch;
    std::unique_ptr<ui::DevWindow> devWindow;  // opened from the gear's settings
    ui::ClickArea display, settings;
    juce::TooltipWindow tooltips{this, 600};

    // What the display shows, to repaint only on change.
    const fuzz::FuzzModel* shownModel = nullptr;
    bool shownOn = true;
    double shownTone = -1.0;
    float meterIn = -100.0f, meterOut = -100.0f;  // dBFS, falling slowly
    juce::String valueLabel, valueText;           // a control being turned
    juce::uint32 valueUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabEditor)
};
