#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <map>

#include "DevPanel.h"
#include "PluginProcessor.h"

// The editor is a rendered top-down photo of one wide wah casting (assets/pedal/build_pedal.py).
// A background image holds everything static; each moving part (rocker, knobs, toggle) is a
// set of pre-rendered frames for a small patch of that image, chosen from the parameter value
// and drawn over the background. Positions come from plugin/ui/manifest.json, in art pixels.

namespace ui {

// One animated patch: `frames` JPEGs of `rect` (art pixels), decoded on demand.
class Layer {
public:
    Layer() = default;
    Layer(const juce::String& name, juce::Rectangle<int> rect, int frames, int featherPixels);
    juce::Rectangle<int> rect;
    int frames = 0;
    const juce::Image& frame(int index);  // clamped; edges feathered so patches blend in

private:
    juce::String name;
    int feather = 1;
    std::map<int, juce::Image> cache;  // a few recently used frames
    std::vector<int> recent;
};

// A slider with no look of its own: the rendered art underneath is the control.
class HiddenSlider : public juce::Slider {
public:
    using juce::Slider::Slider;
    void paint(juce::Graphics&) override {}
    std::function<void()> onClick;  // click without dragging
    void mouseUp(const juce::MouseEvent& e) override;
};

// A 3-way toggle (Source: BUF / SC / HB, Auto: OFF / ENV / LFO). Drag up or down to flip it a
// position at a time, scroll the wheel, or click the top / middle / bottom of it.
class ThreeWayToggle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit ThreeWayToggle(juce::RangedAudioParameter& param);
    int index() const { return current; }
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    std::function<void(bool byUser)> onMoved;

private:
    void moveTo(int target);
    juce::ParameterAttachment attachment;
    int current = 1;
    int dragStart = 1;  // position when the drag began
    bool userMove = false;
    float wheelAccum = 0.0f;  // smooth (trackpad) scrolling adds up to one step
};

// A latching footswitch on a bool parameter: click to toggle.
class Footswitch : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit Footswitch(juce::RangedAudioParameter& param);
    bool isOn() const { return on; }
    int advanceFrame();
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    std::function<void(bool byUser)> onChanged;

private:
    juce::ParameterAttachment attachment;
    bool on = false, userMove = false;
    bool held = false, descending = false;
    int depth = 0;
};

// Transparent hit area for artwork painted by the editor.
class ClickArea : public juce::Component, public juce::SettableTooltipClient {
public:
    ClickArea() { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void mouseEnter(const juce::MouseEvent&) override { if (onHover) onHover(); }
    void mouseExit(const juce::MouseEvent&) override { if (onHover) onHover(); }
    void mouseUp(const juce::MouseEvent& e) override {
        if (e.mouseWasClicked() && onClick) onClick();
    }
    std::function<void()> onClick, onHover;
};

// Setup that rarely changes: expression pedal learn / invert / reset and quality.
class SettingsPanel : public juce::Component, private juce::Timer {
public:
    explicit SettingsPanel(WahLabProcessor& p);
    ~SettingsPanel() override;
    std::function<void()> onDev;  // the Dev panel button
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    WahLabProcessor& processor;
    juce::Label title, rangeStatus, midiStatus, qualityLabel, cpuLabel;
    juce::TextButton learnButton{"Learn"}, invertButton{"Invert"}, resetButton{"Reset"}, devButton{"Dev panel"};
    juce::ComboBox quality;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> qualityAtt;
    int learnFailedTicks = 0;
    int cpuTicks = 0;
};

}  // namespace ui

class WahLabEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit WahLabEditor(WahLabProcessor&);
    ~WahLabEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    // a rendered knob on a parameter
    struct Knob {
        ui::Layer layer;
        ui::HiddenSlider slider;
        std::unique_ptr<SliderAttachment> attachment;
        juce::String label;
        int shown = -1;
    };
    struct Toggle {
        ui::Layer layer;
        std::unique_ptr<ui::ThreeWayToggle> control;
        int shown = -1;
    };
    struct Switch {
        ui::Layer layer;
        std::unique_ptr<ui::Footswitch> control;
        int shown = -1;
    };

    void timerCallback() override;
    void paintDisplay(juce::Graphics&, juce::Rectangle<float> glass);
    void paintGear(juce::Graphics&);
    void showModelMenu();
    void showSettings();
    void showDev();
    // shows a control's name and value on the display for a moment
    void showValue(const juce::String& label, const juce::String& value);
    juce::Rectangle<int> toScreen(juce::Rectangle<int> art) const;
    juce::Rectangle<float> gearArt() const;
    // the display's rows, in layout units; `extra` is empty unless the model has an extra knob
    struct DisplayRows {
        juce::Rectangle<float> top, mid, meters, extra;
    };
    DisplayRows displayRows(bool withExtra) const;
    bool hasExtraKnob() const { return processor.model().knobName != nullptr; }
    int modelIndex() const;

    WahLabProcessor& processor;
    juce::Image background;
    juce::Point<int> artSize;
    float artScale = 1.0f;
    juce::var layers;  // from the manifest
    ui::Layer pedalLayer, modelLayer;
    juce::Rectangle<int> displayArt;

    ui::HiddenSlider pedal, model;
    ui::HiddenSlider extraKnob;  // the model's extra knob (WahModel::knobName), a row on the display
    std::unique_ptr<SliderAttachment> pedalAtt, extraKnobAtt;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<Switch>> switches;
    ui::ClickArea display, settings;
    juce::TooltipWindow tooltips{this, 600};
    std::unique_ptr<ui::DevWindow> devWindow;  // opened from the settings panel

    // What is on screen, to repaint only on change.
    int shownPedal = -1, shownModel = -1;
    const wah::WahModel* shownModelPtr = nullptr;
    double shownPeak = -1.0;
    bool shownWahOn = true;
    float meterIn = -100.0f, meterOut = -100.0f;  // dBFS, falling slowly
    juce::String valueLabel, valueText;           // a control being turned
    juce::uint32 valueUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabEditor)
};
