#include "GutsPanel.h"

#include <cmath>

#include "PartText.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr int kRowHeight = 30, kWidth = 560;
}  // namespace

GutsPanel::GutsPanel(const juce::String& hintText, int nameColumn, int hintRoom)
    : nameWidth(nameColumn), hintHeight(hintRoom) {
    title.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    readoutLabel.setFont(juce::FontOptions(14.0f));
    readoutLabel.setColour(juce::Label::textColourId, kAmber);
    hint.setFont(juce::FontOptions(12.5f));
    hint.setColour(juce::Label::textColourId, kDim);
    hint.setJustificationType(juce::Justification::topLeft);
    hint.setText(hintText, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*>{&title, &readoutLabel, &hint, &resetAllButton, &copy})
        addAndMakeVisible(c);
    for (auto* b : {&resetAllButton, &copy}) {
        b->setColour(juce::TextButton::buttonColourId, kInk);
        b->setColour(juce::TextButton::textColourOffId, kText);
    }
    resetAllButton.onClick = [this] { resetAll(); };
    copy.onClick = [this] {
        juce::SystemClipboard::copyTextToClipboard(summary());
        copiedUntil = juce::Time::getMillisecondCounter() + 1500;
        copy.setButtonText("Copied");
    };
}

void GutsPanel::start() {
    rebuild();
    startTimerHz(10);
}

void GutsPanel::clearRows(const juce::String& text) {
    rows.clear();  // a component leaves its parent when deleted
    title.setText(text, juce::dontSendNotification);
}

void GutsPanel::addRow(const juce::String& name, juce::NormalisableRange<double> range, double modelValue,
                       const juce::String& tip) {
    auto r = std::make_unique<Row>();
    const int index = (int)rows.size();
    r->name.setText(name, juce::dontSendNotification);
    r->name.setFont(juce::FontOptions(13.5f));
    r->name.setTooltip(tip);
    r->slider.textFromValueFunction = [](double v) { return partText(v); };  // before the range shows a value
    r->slider.valueFromTextFunction = [](const juce::String& t) { return parsePart(t); };
    r->slider.setNormalisableRange(range);
    r->slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
    r->slider.setColour(juce::Slider::thumbColourId, kAmber);
    r->slider.setColour(juce::Slider::trackColourId, kAmber.withAlpha(0.4f));
    r->slider.setColour(juce::Slider::textBoxTextColourId, kText);
    r->slider.setColour(juce::Slider::textBoxOutlineColourId, kInk);
    r->slider.setTooltip(tip);
    r->slider.setValue(value(index), juce::dontSendNotification);
    r->slider.onValueChange = [this, index] { setValue(index, rows[(size_t)index]->slider.getValue()); };
    r->reset.setTooltip("Back to the model's value (" + partText(modelValue) + ")");
    r->reset.setColour(juce::TextButton::buttonColourId, kInk);
    r->reset.setColour(juce::TextButton::textColourOffId, kDim);
    r->reset.onClick = [this, index] { setValue(index, NAN); };
    addAndMakeVisible(r->name);
    addAndMakeVisible(r->slider);
    addAndMakeVisible(r->reset);
    rows.push_back(std::move(r));
}

void GutsPanel::fitRows() {
    setSize(kWidth, 70 + kRowHeight * (int)rows.size() + 76 + hintHeight);
    resized();
}

void GutsPanel::timerCallback() {
    if (modelChanged()) rebuild();
    for (int i = 0; i < (int)rows.size(); ++i) {
        auto& r = *rows[(size_t)i];
        if (!r.slider.isMouseButtonDown() && !r.slider.hasKeyboardFocus(true))  // not while dragged or typed in
            r.slider.setValue(value(i), juce::dontSendNotification);
        const bool c = changed(i);
        r.name.setColour(juce::Label::textColourId, c ? kAmber : kText);
        r.reset.setEnabled(c);
    }
    readoutLabel.setText(readout(), juce::dontSendNotification);
    if (copiedUntil != 0 && juce::Time::getMillisecondCounter() > copiedUntil) {
        copiedUntil = 0;
        copy.setButtonText("Copy values");
    }
}

void GutsPanel::paint(juce::Graphics& g) { g.fillAll(kPanel); }

void GutsPanel::resized() {
    auto r = getLocalBounds().reduced(14, 10);
    title.setBounds(r.removeFromTop(24));
    r.removeFromTop(4);
    for (auto& row : rows) {
        auto line = r.removeFromTop(kRowHeight);
        row->name.setBounds(line.removeFromLeft(nameWidth));
        row->reset.setBounds(line.removeFromRight(60).reduced(0, 4));
        row->slider.setBounds(line.withTrimmedRight(6));
    }
    r.removeFromTop(10);
    readoutLabel.setBounds(r.removeFromTop(24));
    r.removeFromTop(6);
    auto buttons = r.removeFromTop(28);
    copy.setBounds(buttons.removeFromLeft(130));
    buttons.removeFromLeft(8);
    resetAllButton.setBounds(buttons.removeFromLeft(100));
    r.removeFromTop(8);
    hint.setBounds(r);
}

}  // namespace ui
