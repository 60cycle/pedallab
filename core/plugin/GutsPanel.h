// What every lab's Guts panel is, for dialing a model in by ear: a title, a row per value (its
// name, a slider, and a button back to the model's value; the name amber while changed), a
// readout of what the values give, Copy (the values as text, to paste back into the model) and
// Reset all, and a hint. The lab says what the rows are and where their values live.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace ui {

class GutsPanel : public juce::Component, private juce::Timer {
public:
    void paint(juce::Graphics&) override;
    void resized() override;

protected:
    // `nameWidth`: the rows' name column; `hintHeight`: room for the hint.
    GutsPanel(const juce::String& hint, int nameWidth, int hintHeight);
    // Once the lab's panel is constructed: the rows, then updating them.
    void start();

    // ---- what the lab provides
    virtual bool modelChanged() const = 0;  // the rows are another model's: rebuild()
    // Sets the rows for the current model: setTitle, addRow for each, then sizes the panel.
    virtual void rebuild() = 0;
    virtual double value(int row) const = 0;  // in effect
    virtual bool changed(int row) const = 0;  // differs from the model's
    virtual void setValue(int row, double value) = 0;  // NaN: back to the model's
    virtual void resetAll() = 0;
    virtual juce::String readout() const = 0;  // what the values give
    virtual juce::String summary() const = 0;  // the values in effect, as text to paste back

    // ---- for rebuild()
    void clearRows(const juce::String& title);
    void addRow(const juce::String& name, juce::NormalisableRange<double> range, double modelValue,
                const juce::String& tip);
    void fitRows();  // sizes the panel to its rows

private:
    struct Row {
        juce::Label name;
        juce::Slider slider{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
        juce::TextButton reset{"model"};
    };
    void timerCallback() override;

    const int nameWidth, hintHeight;
    juce::Label title, readoutLabel, hint;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton resetAllButton{"Reset all"}, copy{"Copy values"};
    juce::uint32 copiedUntil = 0;
};

}  // namespace ui
