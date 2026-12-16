#include "GutsPanel.h"

#include <cmath>

#include "Icons.h"
#include "PartText.h"
#include "Screen.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr int kWidth = 560, kPad = 20, kHeader = 38, kRowHeight = 38, kReadout = 36, kButtons = 30;
constexpr int kGap = 14, kValueWidth = 76, kBox = 28;

float textWidth(const juce::Font& f, const juce::String& text) { return juce::GlyphArrangement::getStringWidth(f, text); }

// A row's name, amber while its value differs from the model's, and its unit, dim.
struct NameCell : juce::Component, juce::SettableTooltipClient {
    juce::String name, unit;
    bool lit = false;
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setFont(font(13.0f, false));
        g.setColour(lit ? kAmber : kText);
        g.drawText(name, r, juce::Justification::centredLeft, true);
        if (unit.isEmpty()) return;
        r.removeFromLeft(textWidth(font(13.0f, false), name) + 5.0f);
        g.setFont(font(12.0f, false));
        g.setColour(kDim);
        g.drawText("(" + unit + ")", r, juce::Justification::centredLeft, true);
    }
};

// The value, to type in: an outlined box on ink, amber edged while typed in.
struct ValueBox : juce::Label {
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(kInk);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(isBeingEdited() ? kAmber : kLine);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
        juce::Label::paint(g);
    }
    void editorShown(juce::TextEditor*) override { repaint(); }
    void editorAboutToBeHidden(juce::TextEditor*) override { repaint(); }
};

// Back to the model's value: the turn-back icon in an outlined square, faded while it is.
struct ResetButton : juce::Button {
    ResetButton() : juce::Button("Back to the model's value") {}
    void paintButton(juce::Graphics& g, bool over, bool) override {
        const float alpha = isEnabled() ? 1.0f : 0.3f;
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour((over && isEnabled() ? kDim : kLine).withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
        g.setColour(kText.withMultipliedAlpha(alpha));
        icons::stroke(g, icons::reset(), r.withSizeKeepingCentre(14.0f, 14.0f), 1.6f);
    }
};
}  // namespace

// The sliders: a thin track filled to the thumb (brass, amber while changed), a round thumb.
struct GutsPanel::Look : juce::LookAndFeel_V4 {
    Look() {
        setColour(juce::TextEditor::highlightColourId, kAmber.withAlpha(0.35f));
        setColour(juce::TextEditor::highlightedTextColourId, kText);
        setColour(juce::CaretComponent::caretColourId, kAmber);
    }
    int getSliderThumbRadius(juce::Slider&) override { return 7; }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                          juce::Slider::SliderStyle, juce::Slider& s) override {
        const float cy = (float)y + (float)h * 0.5f;
        const auto track = juce::Rectangle<float>((float)x, cy - 2.0f, (float)w, 4.0f);
        g.setColour(kLine);
        g.fillRoundedRectangle(track, 2.0f);
        g.setColour(s.findColour(juce::Slider::trackColourId));
        g.fillRoundedRectangle(track.withRight(pos), 2.0f);
        g.setColour(kPanel);
        g.fillEllipse(juce::Rectangle<float>(14.0f, 14.0f).withCentre({pos, cy}));
        g.setColour(s.findColour(juce::Slider::thumbColourId));
        g.fillEllipse(juce::Rectangle<float>(11.0f, 11.0f).withCentre({pos, cy}));
    }
};

struct GutsPanel::Row {
    NameCell name;
    juce::Slider slider{juce::Slider::LinearHorizontal, juce::Slider::NoTextBox};
    ValueBox value;
    ResetButton reset;
    bool lit = true;  // set false by light() at once

    void light(bool on) {
        if (on == lit) return;
        lit = on;
        name.lit = on;
        name.repaint();
        slider.setColour(juce::Slider::trackColourId, on ? kAmber : kBrass);
        slider.setColour(juce::Slider::thumbColourId, on ? kAmber : kText);
        value.setColour(juce::Label::textColourId, on ? kAmber : kText);
        reset.setEnabled(on);
    }
};

GutsPanel::GutsPanel(const juce::String& hintString, const juce::String& readoutLabel)
    : look(std::make_unique<Look>()), readoutName(readoutLabel) {
    hintText.setText(hintString);
    hintText.setFont(font(12.0f, false));
    hintText.setColour(kDim);
    hintText.setLineSpacing(4.0f);
    hint.createLayout(hintText, (float)(kWidth - 2 * kPad));
    for (auto* b : {&resetAllButton, &copy}) {
        styleButton(*b);
        addAndMakeVisible(b);
    }
    resetAllButton.onClick = [this] { resetAll(); };
    copy.onClick = [this] {
        juce::SystemClipboard::copyTextToClipboard(summary());
        copiedUntil = juce::Time::getMillisecondCounter() + 1500;
        copy.setButtonText("Copied");
        copy.setColour(juce::TextButton::textColourOffId, kAmber);
    };
}

GutsPanel::~GutsPanel() = default;

void GutsPanel::start() {
    rebuild();
    timerCallback();
    startTimerHz(10);
}

void GutsPanel::clearRows(const juce::String& name, const juce::String& id) {
    rows.clear();  // a component leaves its parent when deleted
    model = name;
    modelId = id;
    repaint();
}

void GutsPanel::addRow(const juce::String& name, const juce::String& unit, juce::NormalisableRange<double> range,
                       double modelValue, const juce::String& tip) {
    auto r = std::make_unique<Row>();
    const int index = (int)rows.size();
    r->name.name = name;
    r->name.unit = unit;
    r->name.setTooltip(tip);

    r->slider.setLookAndFeel(look.get());
    r->slider.setNormalisableRange(range);
    r->slider.setTooltip(tip);
    r->slider.setValue(value(index), juce::dontSendNotification);
    r->slider.onValueChange = [this, index] { setValue(index, rows[(size_t)index]->slider.getValue()); };

    r->value.setLookAndFeel(look.get());
    r->value.setFont(font(13.0f, false));
    r->value.setJustificationType(juce::Justification::centredRight);
    r->value.setBorderSize({0, 8, 0, 8});
    r->value.setEditable(true, true, false);
    r->value.setColour(juce::Label::textWhenEditingColourId, kText);
    r->value.setColour(juce::Label::outlineWhenEditingColourId, juce::Colours::transparentBlack);
    r->value.setTooltip(tip);
    r->value.onTextChange = [this, index, range] {
        const double v = parsePart(rows[(size_t)index]->value.getText());
        if (std::isfinite(v)) setValue(index, range.snapToLegalValue(v));
    };

    r->reset.setTooltip("Back to the model's value (" + partText(modelValue) + ")");
    r->reset.onClick = [this, index] { setValue(index, NAN); };
    r->light(false);

    for (auto* c : std::initializer_list<juce::Component*>{&r->name, &r->slider, &r->value, &r->reset})
        addAndMakeVisible(c);
    rows.push_back(std::move(r));
}

void GutsPanel::fitRows() {
    float widest = 0.0f;
    for (const auto& r : rows) {
        float w = textWidth(font(13.0f, false), r->name.name);
        if (r->name.unit.isNotEmpty()) w += 5.0f + textWidth(font(12.0f, false), "(" + r->name.unit + ")");
        widest = std::max(widest, w);
    }
    nameWidth = juce::jlimit(100, 230, (int)std::ceil(widest) + 2);
    const int hintHeight = (int)std::ceil(hint.getHeight());
    setSize(kWidth, kPad + kHeader + 12 + kRowHeight * (int)rows.size() + 14 + kReadout + 14 + kButtons + 16 + 1 +
                        12 + hintHeight + kPad);
    resized();
}

void GutsPanel::timerCallback() {
    if (modelChanged()) rebuild();
    bool any = false;
    for (int i = 0; i < (int)rows.size(); ++i) {
        auto& r = *rows[(size_t)i];
        const double v = value(i);
        if (!r.slider.isMouseButtonDown() && !r.slider.hasKeyboardFocus(true))  // not while dragged
            r.slider.setValue(v, juce::dontSendNotification);
        if (!r.value.isBeingEdited()) r.value.setText(partText(v), juce::dontSendNotification);
        const bool c = changed(i);
        r.light(c);
        any = any || c;
    }
    if (any != anyChanged) {
        anyChanged = any;
        repaint(headerArea());
    }
    if (const auto text = readout(); text != readoutText) {
        readoutText = text;
        repaint(readoutArea());
    }
    if (copiedUntil != 0 && juce::Time::getMillisecondCounter() > copiedUntil) {
        copiedUntil = 0;
        copy.setButtonText("Copy values");
        copy.setColour(juce::TextButton::textColourOffId, kText);
    }
}

juce::Rectangle<int> GutsPanel::headerArea() const { return {kPad, kPad, kWidth - 2 * kPad, kHeader}; }

juce::Rectangle<int> GutsPanel::readoutArea() const {
    return {kPad, kPad + kHeader + 12 + kRowHeight * (int)rows.size() + 14, kWidth - 2 * kPad, kReadout};
}

void GutsPanel::paint(juce::Graphics& g) {
    g.fillAll(kPanel);

    // the model on glass, as the top bar's preset window: GUTS, the name lit, EDITED, the id
    const auto header = headerArea().toFloat();
    paintGlassPanel(g, header);
    auto r = header.reduced(14.0f, 0.0f);
    const auto labelFont = font(11.0f, true, 0.14f);
    g.setColour(kBrass);
    g.setFont(labelFont);
    g.drawText("GUTS", r.removeFromLeft(textWidth(labelFont, "GUTS") + 2.0f), juce::Justification::centredLeft);
    r.removeFromLeft(12.0f);
    const auto idFont = font(11.0f, true, 0.12f);
    const auto id = modelId.toUpperCase();
    g.setFont(idFont);
    g.drawText(id, r.removeFromRight(textWidth(idFont, id) + 2.0f), juce::Justification::centredRight);
    if (anyChanged) {
        r.removeFromRight(10.0f);
        const auto tagFont = font(10.0f, true, 0.1f);
        const float w = textWidth(tagFont, "EDITED") + 10.0f;
        const auto tag = r.removeFromRight(w).withSizeKeepingCentre(w, 16.0f);
        g.fillRoundedRectangle(tag, 3.0f);
        g.setColour(kScreen);
        g.setFont(tagFont);
        g.drawText("EDITED", tag, juce::Justification::centred);
    }
    r.removeFromRight(10.0f);
    glowText(g, model.toUpperCase(), r, 15.0f, true, juce::Justification::centredLeft, kAmber);

    // the readout on glass: what it is, then the values lit, smaller if they would not fit
    const auto box = readoutArea().toFloat();
    paintGlassPanel(g, box);
    r = box.reduced(14.0f, 0.0f);
    const auto name = readoutName.toUpperCase();
    g.setColour(kBrass);
    g.setFont(labelFont);
    g.drawText(name, r.removeFromLeft(textWidth(labelFont, name) + 2.0f), juce::Justification::centredLeft);
    r.removeFromLeft(14.0f);
    const float wide = textWidth(font(13.0f, true), readoutText);
    const float height = wide > r.getWidth() ? std::max(10.0f, 13.0f * r.getWidth() / wide) : 13.0f;
    glowText(g, readoutText, r, height, true, juce::Justification::centredLeft, kAmber);

    // the hint under a rule
    const int hintTop = getHeight() - kPad - (int)std::ceil(hint.getHeight());
    g.setColour(kLine);
    g.fillRect(0, hintTop - 13, getWidth(), 1);
    hint.draw(g, juce::Rectangle<float>((float)kPad, (float)hintTop, (float)(kWidth - 2 * kPad), hint.getHeight()));
}

void GutsPanel::resized() {
    auto r = getLocalBounds().reduced(kPad);
    r.removeFromTop(kHeader + 12);
    for (auto& row : rows) {
        auto line = r.removeFromTop(kRowHeight);
        row->name.setBounds(line.removeFromLeft(nameWidth));
        line.removeFromLeft(kGap);
        row->reset.setBounds(line.removeFromRight(kBox).withSizeKeepingCentre(kBox, kBox));
        line.removeFromRight(kGap);
        row->value.setBounds(line.removeFromRight(kValueWidth).withSizeKeepingCentre(kValueWidth, kBox));
        line.removeFromRight(kGap);
        row->slider.setBounds(line.withSizeKeepingCentre(line.getWidth(), 20));
    }
    r.removeFromTop(14 + kReadout + 14);
    auto buttons = r.removeFromTop(kButtons);
    copy.setBounds(buttons.removeFromRight(110));
    buttons.removeFromRight(8);
    resetAllButton.setBounds(buttons.removeFromRight(84));
}

}  // namespace ui
