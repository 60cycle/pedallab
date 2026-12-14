// The editor is a rendered top-down photo of one wide wah casting (Art.h): the background holds
// everything static, each moving part shows the frame for its control's value, and the display
// and the settings gear are drawn over it (Overlays.h). The controls themselves draw nothing
// (Controls.h).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <vector>

#include "Art.h"
#include "Controls.h"
#include "DevPanel.h"
#include "Overlays.h"
#include "PluginProcessor.h"

class WahLabEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit WahLabEditor(WahLabProcessor&);
    ~WahLabEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    // A patch of the artwork showing one of its frames: the one for its control's state.
    struct Animated {
        ui::Layer layer;
        std::function<int()> frameNow;
        int shown = -1;  // on screen now
    };
    struct Knob {  // a rendered knob on a parameter
        Animated art;
        ui::HiddenSlider slider;
        std::unique_ptr<SliderAttachment> attachment;
        juce::String label;
    };
    struct Toggle {
        Animated art;
        std::unique_ptr<ui::ThreeWayToggle> control;
    };
    struct Switch {
        Animated art;
        std::unique_ptr<ui::Footswitch> control;
    };

    void timerCallback() override;
    ui::Layer layer(const char* id) const;  // a manifest layer
    void addKnob(const char* layerId, const char* param, const char* label, int sensitivity, const char* tooltip);
    void addToggle(const char* layerId, const char* param, const char* label, const char* tooltip);
    void addSwitch(const char* layerId, const char* param, const char* label, const char* tooltip);
    void showModelMenu();
    void showSettings();
    void showDev();
    // shows a control's name and value on the display for a moment
    void showValue(const juce::String& label, const juce::String& value);
    juce::Rectangle<int> toScreen(juce::Rectangle<int> art) const;
    juce::Rectangle<float> glass() const;  // the display, in layout units
    ui::DisplayState displayState();

    WahLabProcessor& processor;
    juce::Image background;
    juce::Point<int> artSize;
    float artScale = 1.0f;  // art pixels per layout unit
    juce::var layers;       // from the manifest
    juce::Rectangle<int> displayArt;
    float glassCorner = 0.0f;  // the glass's corner radius, in layout units
    Animated pedalArt, modelArt;
    std::vector<Animated*> animated;  // every patch, in drawing order

    ui::HiddenSlider pedal, model;
    ui::HiddenSlider extraKnob;  // the model's extra knob (WahModel::knobName), a row on the display
    std::unique_ptr<SliderAttachment> pedalAtt, extraKnobAtt;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<Switch>> switches;
    ui::ClickArea display, settings;
    juce::TooltipWindow tooltips{this, 600};
    std::unique_ptr<ui::DevWindow> devWindow;  // opened from the settings panel

    // What the display shows, to repaint only on change.
    const wah::WahModel* shownModel = nullptr;
    double shownPeak = -1.0;
    bool shownWahOn = true;
    float meterIn = -100.0f, meterOut = -100.0f;  // dBFS, falling slowly
    juce::String valueLabel, valueText;           // a control being turned
    juce::uint32 valueUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabEditor)
};
