#include "DevPanel.h"

#include <cmath>

namespace ui {

namespace {
const juce::Colour kAmber(0xffeaa03c), kText(0xffe9e4d8), kDim(0xff8f8f94), kPanel(0xff222224), kInk(0xff141415);
constexpr int kRowHeight = 30, kWidth = 560;

juce::String num(double v) {
    if (v >= 1e6) return juce::String(v / 1e6, 2) + "M";
    if (v >= 1e4) return juce::String(v / 1e3, 1) + "k";
    return juce::String(v, v >= 100.0 ? 0 : v >= 10.0 ? 1 : 3);
}

double parse(const juce::String& text) {  // "4.7k", "1M", "95"
    const auto t = text.trim();
    const double v = t.getDoubleValue();
    if (t.endsWithIgnoreCase("k")) return v * 1e3;
    if (t.endsWithChar('M') || t.endsWithIgnoreCase("meg")) return v * 1e6;
    return v;
}

juce::NormalisableRange<double> logRange(double lo, double hi) {
    return {lo, hi, [](double a, double b, double p) { return a * std::pow(b / a, p); },
            [](double a, double b, double v) { return std::log(v / a) / std::log(b / a); },
            [](double a, double b, double v) { return juce::jlimit(a, b, v); }};
}

juce::String peakText(const wah::PeakInfo& p) {
    if (!p.stable) return "OSCILLATES";
    const double hz = p.hz;
    return (hz >= 1000.0 ? juce::String(hz / 1000.0, 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz") +
           "  Q " + juce::String(p.q, 1);
}
}  // namespace

DevPanel::DevPanel(WahLabProcessor& p) : processor(p) {
    title.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    readout.setFont(juce::FontOptions(14.0f));
    readout.setColour(juce::Label::textColourId, kAmber);
    hint.setFont(juce::FontOptions(12.5f));
    hint.setColour(juce::Label::textColourId, kDim);
    hint.setJustificationType(juce::Justification::topLeft);
    hint.setText("Travel moves at once. Part values rebuild the circuit when the slider stops (a short click). "
                 "Readout: the wah's resonance at stock Q and Range, Original response. Copy, and paste the "
                 "values back to have them put in the model.",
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
    title.setText("Dev: " + juce::String::fromUTF8(m.name) + "  (" + m.id + ")", juce::dontSendNotification);

    auto addRow = [this](const juce::String& name, juce::NormalisableRange<double> range, double modelValue,
                         const juce::String& tip) {
        auto r = std::make_unique<Row>();
        const int index = (int)rows.size();
        r->name.setText(name, juce::dontSendNotification);
        r->name.setFont(juce::FontOptions(13.5f));
        r->name.setTooltip(tip);
        r->modelValue = modelValue;
        r->slider.setNormalisableRange(range);
        r->slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
        r->slider.textFromValueFunction = [](double v) { return num(v); };
        r->slider.valueFromTextFunction = [](const juce::String& t) { return parse(t); };
        r->slider.setColour(juce::Slider::thumbColourId, kAmber);
        r->slider.setColour(juce::Slider::trackColourId, kAmber.withAlpha(0.4f));
        r->slider.setColour(juce::Slider::textBoxTextColourId, kText);
        r->slider.setColour(juce::Slider::textBoxOutlineColourId, kInk);
        r->slider.setTooltip(tip);
        r->slider.setValue(shownValue(index), juce::dontSendNotification);
        r->slider.onValueChange = [this, index] { userChanged(index, rows[(size_t)index]->slider.getValue()); };
        r->reset.setTooltip("Back to the model's value (" + num(modelValue) + ")");
        r->reset.setColour(juce::TextButton::buttonColourId, kInk);
        r->reset.setColour(juce::TextButton::textColourOffId, kDim);
        r->reset.onClick = [this, index] { userChanged(index, NAN); };
        addAndMakeVisible(r->name);
        addAndMakeVisible(r->slider);
        addAndMakeVisible(r->reset);
        rows.push_back(std::move(r));
    };
    addRow("Taper base", logRange(1.0, 1e6), m.taperBase,
           "How the pot's resistance follows the pedal: 1 = linear, higher = more of the sweep near the heel "
           "(t = (base^r - 1) / (base - 1)).");
    addRow("Heel rotation", {0.0, 1.0, 0.001}, m.heelRotation,
           "How far the pot is turned with the heel down, 0..1 of its rotation (pot position t = 1: the heel end).");
    addRow("Toe rotation", {0.0, 1.0, 0.001}, m.toeRotation, "How far the pot is turned with the toe down, 0..1.");
    for (int i = 0; i < m.numParts(); ++i) {
        const auto& spec = m.parts[(size_t)i];
        addRow(juce::String(spec.name) + " (" + spec.unit + ")", logRange(spec.min, spec.max), spec.value,
               juce::String(spec.name) + ": " + num(spec.min) + " .. " + num(spec.max) + " " + spec.unit +
                   ", the model's value " + num(spec.value) + ".");
    }
    setSize(kWidth, 70 + kRowHeight * (int)rows.size() + 130);
    resized();
    processor.dev().measure();
}

double DevPanel::shownValue(int row) const {
    const auto& t = processor.dev().tuned();
    if (row == kTaper) return t.taperBase;
    if (row == kHeel) return t.heelRotation;
    if (row == kToe) return t.toeRotation;
    return processor.dev().parts()[(size_t)(row - kFirstPart)];
}

bool DevPanel::changed(int row) const {
    const auto t = processor.dev().tweaks();
    const double v = row == kTaper ? t.taper : row == kHeel ? t.heel : row == kToe ? t.toe : t.parts[(size_t)(row - kFirstPart)];
    return !std::isnan(v);
}

void DevPanel::userChanged(int row, double value) {
    auto t = processor.dev().tweaks();
    (row == kTaper ? t.taper : row == kHeel ? t.heel : row == kToe ? t.toe : t.parts[(size_t)(row - kFirstPart)]) = value;
    processor.dev().setTweaks(t);
}

void DevPanel::timerCallback() {
    if (&processor.model() != shownModel) rebuild();
    for (int i = 0; i < (int)rows.size(); ++i) {
        auto& r = *rows[(size_t)i];
        if (!r.slider.isMouseButtonDown() && !r.slider.hasKeyboardFocus(true))  // not while dragged or typed in
            r.slider.setValue(shownValue(i), juce::dontSendNotification);
        const bool c = changed(i);
        r.name.setColour(juce::Label::textColourId, c ? kAmber : kText);
        r.reset.setEnabled(c);
    }
    const auto ro = processor.dev().readout();
    juce::String text = ro.valid ? "Heel " + peakText(ro.heel) + "    Mid " + peakText(ro.mid) + "    Toe " + peakText(ro.toe)
                                 : juce::String("Heel / mid / toe: measuring...");
    if (ro.valid && ro.measuring) text << "   (measuring...)";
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
        row->name.setBounds(line.removeFromLeft(170));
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

DevWindow::DevWindow(WahLabProcessor& p) : juce::DocumentWindow("WahLab dev", kPanel, juce::DocumentWindow::closeButton) {
    setUsingNativeTitleBar(true);
    setContentOwned(new DevPanel(p), true);
    setResizable(false, false);
    setAlwaysOnTop(true);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
}

}  // namespace ui
