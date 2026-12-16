// The top bar's small boxes, each in a callout: the copy button's question (ConfirmCopy) and the
// box for naming a preset (SaveBox). Both are a Dialog: a title, Cancel and an amber OK.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class LabProcessor;
class Presets;

namespace ui {

// Closes the callout `content` is in (JUCE deletes it later, not during this call).
void dismissCallout(juce::Component& content);

// A box for a callout, on the panel's grey: the title at the top, Cancel and OK (amber, the one to
// press) at the bottom right. Cancel closes it.
class Dialog : public juce::Component {
public:
    void paint(juce::Graphics& g) override;

protected:
    explicit Dialog(const juce::String& okText);
    void close() { dismissCallout(*this); }
    // Places the buttons, OK `okWidth` wide; returns the rest, inside the margins.
    juce::Rectangle<int> placeButtons(int okWidth);
    juce::Rectangle<int> inside() const { return getLocalBounds().reduced(16, 14); }

    juce::Label title;
    juce::TextButton cancel{"Cancel"}, ok;
};

// Asks before the slot playing replaces the other, under the copy button.
class ConfirmCopy final : public Dialog {
public:
    ConfirmCopy(int from, std::function<void()> copy);
    void resized() override;

private:
    std::function<void()> onCopy;
    juce::Label note;
};

// The box for naming a preset, from the bar's menu: a new one (and whether it keeps the input),
// or yours renamed.
class SaveBox final : public Dialog {
public:
    SaveBox(LabProcessor& lab, bool rename);
    std::function<void(const juce::String& name, bool withInput)> onDone;
    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    void nameChanged();
    void commit();
    Presets& presets;
    const bool renaming;
    juce::String model;
    juce::Label nameLabel, hint;
    juce::TextEditor name;
    juce::ToggleButton withInput{"Store the input too (SOURCE, DRIVE)"};
};

}  // namespace ui
