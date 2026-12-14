#include "DevPanel.h"

#include <cmath>

#include "PartText.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr int kRowHeight = 30, kWidth = 560;
}  // namespace

DevPanel::DevPanel(FuzzLabProcessor& p) : processor(p) {
    title.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    readout.setFont(juce::FontOptions(14.0f));
    readout.setColour(juce::Label::textColourId, kAmber);
    hint.setFont(juce::FontOptions(12.5f));
    hint.setColour(juce::Label::textColourId, kDim);
    hint.setJustificationType(juce::Justification::topLeft);
    hint.setText("Part values rebuild the circuit when the slider stops (a short click). Leakage is Icbo, the "
                 "collector-base leakage with the emitter open; a base-open tester reads about (gain + 1) times "
                 "that. Bias: the DC voltages at the operating point. Copy, and paste the values back to have "
                 "them put in the model.",
                 juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*>{&title, &readout, &hint, &resetAll, &copy})
        addAndMakeVisible(c);
    for (auto* b : {&resetAll, &copy}) {
        b->setColour(juce::TextButton::buttonColourId, kInk);
        b->setColour(juce::TextButton::textColourOffId, kText);
    }
    resetAll.onClick = [this] { processor.dev().setTweaks({}); };
    copy.onClick = [this] {
        juce::SystemClipboard::copyTextToClipboard(processor.dev().summary());
        copiedUntil = juce::Time::getMillisecondCounter() + 1500;
        copy.setButtonText("Copied");
    };
    rebuild();
    startTimerHz(10);
}

void DevPanel::rebuild() {
    const auto& m = processor.model();
    shownModel = &m;
    rows.clear();  // a component leaves its parent when deleted
    title.setText("Guts: " + juce::String::fromUTF8(m.name) + "  (" + m.id + ")", juce::dontSendNotification);
    const auto values = processor.dev().parts();
    for (int i = 0; i < m.numParts(); ++i) {
        const auto& spec = m.parts[(size_t)i];
        const juce::String unit = juce::String(spec.unit).isEmpty() ? juce::String() : " (" + juce::String(spec.unit) + ")";
        const juce::String tip = juce::String(spec.name) + ": " + partText(spec.min) + " .. " + partText(spec.max) +
                                 " " + spec.unit + ", the model's value " + partText(spec.value) + ".";
        auto r = std::make_unique<Row>();
        r->name.setText(juce::String(spec.name) + unit, juce::dontSendNotification);
        r->name.setFont(juce::FontOptions(13.5f));
        r->name.setTooltip(tip);
        r->slider.textFromValueFunction = [](double v) { return partText(v); };  // before the range shows a value
        r->slider.valueFromTextFunction = [](const juce::String& t) { return parsePart(t); };
        r->slider.setNormalisableRange(logRange(spec.min, spec.max));
        r->slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
        r->slider.setColour(juce::Slider::thumbColourId, kAmber);
        r->slider.setColour(juce::Slider::trackColourId, kAmber.withAlpha(0.4f));
        r->slider.setColour(juce::Slider::textBoxTextColourId, kText);
        r->slider.setColour(juce::Slider::textBoxOutlineColourId, kInk);
        r->slider.setTooltip(tip);
        r->slider.setValue(values[(size_t)i], juce::dontSendNotification);
        r->slider.onValueChange = [this, i] { userChanged(i, rows[(size_t)i]->slider.getValue()); };
        r->reset.setTooltip("Back to the model's value (" + partText(spec.value) + ")");
        r->reset.setColour(juce::TextButton::buttonColourId, kInk);
        r->reset.setColour(juce::TextButton::textColourOffId, kDim);
        r->reset.onClick = [this, i] { userChanged(i, NAN); };
        addAndMakeVisible(r->name);
        addAndMakeVisible(r->slider);
        addAndMakeVisible(r->reset);
        rows.push_back(std::move(r));
    }
    setSize(kWidth, 70 + kRowHeight * (int)rows.size() + 150);
    resized();
}

void DevPanel::userChanged(int row, double value) {
    auto t = processor.dev().tweaks();
    t.parts[(size_t)row] = value;
    processor.dev().setTweaks(t);
}

void DevPanel::timerCallback() {
    if (&processor.model() != shownModel) rebuild();
    const auto values = processor.dev().parts();
    const auto t = processor.dev().tweaks();
    for (size_t i = 0; i < rows.size(); ++i) {
        auto& r = *rows[i];
        if (!r.slider.isMouseButtonDown() && !r.slider.hasKeyboardFocus(true))  // not while dragged or typed in
            r.slider.setValue(values[i], juce::dontSendNotification);
        const bool changed = !std::isnan(t.parts[i]);
        r.name.setColour(juce::Label::textColourId, changed ? kAmber : kText);
        r.reset.setEnabled(changed);
    }
    juce::String text = "Bias:";
    if (processor.dev().biasValid()) {
        for (const auto& b : processor.dev().bias())
            if (b.name != nullptr) text << "   " << b.name << " " << juce::String(b.volts, 2) << " V";
    } else {
        text << "   no DC operating point with these values";
    }
    readout.setText(text, juce::dontSendNotification);
    if (copiedUntil != 0 && juce::Time::getMillisecondCounter() > copiedUntil) {
        copiedUntil = 0;
        copy.setButtonText("Copy values");
    }
}

void DevPanel::paint(juce::Graphics& g) { g.fillAll(kPanel); }

void DevPanel::resized() {
    auto r = getLocalBounds().reduced(14, 10);
    title.setBounds(r.removeFromTop(24));
    r.removeFromTop(4);
    for (auto& row : rows) {
        auto line = r.removeFromTop(kRowHeight);
        row->name.setBounds(line.removeFromLeft(200));
        row->reset.setBounds(line.removeFromRight(60).reduced(0, 4));
        row->slider.setBounds(line.withTrimmedRight(6));
    }
    r.removeFromTop(10);
    readout.setBounds(r.removeFromTop(24));
    r.removeFromTop(6);
    auto buttons = r.removeFromTop(28);
    copy.setBounds(buttons.removeFromLeft(130));
    buttons.removeFromLeft(8);
    resetAll.setBounds(buttons.removeFromLeft(100));
    r.removeFromTop(8);
    hint.setBounds(r);
}

DevWindow::DevWindow(FuzzLabProcessor& p) : juce::DocumentWindow("FuzzLab Guts", kPanel, juce::DocumentWindow::closeButton) {
    setUsingNativeTitleBar(true);
    setContentOwned(new DevPanel(p), true);
    setResizable(false, false);
    setAlwaysOnTop(true);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
}

}  // namespace ui
