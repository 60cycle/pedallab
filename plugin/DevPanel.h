#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "PluginProcessor.h"

namespace ui {

// The dev panel, for dialing a model in by ear (see WahLabProcessor::DevTweaks): the current
// model's pedal travel and part values, what they give (resonant peak and Q at heel, mid and
// toe, measured in the background), and Copy, for the values as text.
class DevPanel : public juce::Component, private juce::Timer {
public:
    explicit DevPanel(WahLabProcessor& p);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    // rows: taper, heel, toe, then the model's parts
    enum { kTaper, kHeel, kToe, kFirstPart };
    struct Row {
        juce::Label name;
        juce::Slider slider{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
        juce::TextButton reset{"model"};
        double modelValue = 0.0;
    };
    void rebuild();  // rows for the current model
    void timerCallback() override;
    void userChanged(int row, double value);  // NaN: back to the model's value
    double shownValue(int row) const;          // in effect
    bool changed(int row) const;               // differs from the model (an override is set)

    WahLabProcessor& processor;
    const wah::WahModel* shownModel = nullptr;
    juce::Label title, readout, hint;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton resetAll{"Reset all"}, copy{"Copy values"};
    juce::uint32 copiedUntil = 0;
};

class DevWindow : public juce::DocumentWindow {
public:
    explicit DevWindow(WahLabProcessor& p);
    void closeButtonPressed() override { setVisible(false); }
};

}  // namespace ui
