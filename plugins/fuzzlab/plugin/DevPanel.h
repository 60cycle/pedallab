#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "PluginProcessor.h"

namespace ui {

// The Guts panel, for dialing a model in by ear (DevTuning does the work): the current model's
// part values, the DC bias they give (what a builder measures to set a pedal up), and Copy,
// for the values as text.
class DevPanel : public juce::Component, private juce::Timer {
public:
    explicit DevPanel(FuzzLabProcessor& p);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Row {
        juce::Label name;
        juce::Slider slider{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
        juce::TextButton reset{"model"};
    };
    void rebuild();  // rows for the current model
    void timerCallback() override;
    void userChanged(int row, double value);  // NaN: back to the model's value

    FuzzLabProcessor& processor;
    const fuzz::FuzzModel* shownModel = nullptr;
    juce::Label title, readout, hint;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton resetAll{"Reset all"}, copy{"Copy values"};
    juce::uint32 copiedUntil = 0;
};

class DevWindow : public juce::DocumentWindow {
public:
    explicit DevWindow(FuzzLabProcessor& p);
    void closeButtonPressed() override { setVisible(false); }
};

}  // namespace ui
