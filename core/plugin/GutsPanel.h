// What every lab's Guts panel is, for dialing a model in by ear, in the top bar's look: the model
// on glass (EDITED while a value differs), a row per value (its name and unit, a slider, the value
// to type in, a button back to the model's; amber while changed), a readout on glass of what the
// values give, Reset all and Copy (the values as text, to paste back into the model), and a hint.
// The lab says what the rows are and where their values live.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "Parts.h"

namespace ui {

class GutsPanel : public juce::Component, private juce::Timer {
public:
    ~GutsPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;

protected:
    // `readoutName`: what the readout is ("Bias"), its label on the glass.
    GutsPanel(const juce::String& hint, const juce::String& readoutName);
    // Once the lab's panel is constructed: the rows, then updating them.
    void start();

    // ---- what the lab provides
    virtual bool modelChanged() const = 0;  // the rows are another model's: rebuild()
    // Sets the rows for the current model: clearRows, addRow for each, then fitRows.
    virtual void rebuild() = 0;
    virtual double value(int row) const = 0;  // in effect
    virtual bool changed(int row) const = 0;  // differs from the model's
    virtual void setValue(int row, double value) = 0;  // NaN: back to the model's
    virtual void resetAll() = 0;
    virtual juce::String readout() const = 0;  // what the values give
    virtual juce::String summary() const = 0;  // the values in effect, as text to paste back

    // ---- for rebuild()
    // `model`: its name, as the lab shows it.
    void clearRows(const juce::String& model);
    // `unit` may be empty.
    void addRow(const juce::String& name, const juce::String& unit, juce::NormalisableRange<double> range,
                double modelValue, const juce::String& tip);
    // A row for one of the model's part values: its range on a log scale, and a tip with the range
    // and the model's value.
    void addPartRow(const pedal::PartSpec& spec);
    void fitRows();  // sizes the panel to its rows

private:
    struct Look;
    struct Row;
    void timerCallback() override;
    juce::Rectangle<int> headerArea() const;
    juce::Rectangle<int> readoutArea() const;

    std::unique_ptr<Look> look;  // outlives the rows, whose sliders use it
    const juce::String readoutName;
    juce::AttributedString hintText;
    juce::TextLayout hint;
    juce::String model, readoutText;
    bool anyChanged = false;
    int nameWidth = 0;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton resetAllButton{"Reset all"}, copy{"Copy values"};
    juce::uint32 copiedUntil = 0;
};

}  // namespace ui
