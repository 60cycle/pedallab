#include "Settings.h"

#include <cmath>

#include "Dialogs.h"
#include "DriveMatch.h"
#include "Icons.h"
#include "SupportAsk.h"
#include "Theme.h"

namespace ui {

namespace {
const juce::Colour kCardRule = kInk.interpolatedWith(kLine, 0.45f);  // between a card's rows: darker than line

// `r` filled, rounded only at the corners named.
void fillCorners(juce::Graphics& g, juce::Rectangle<float> r, float radius, bool topLeft, bool topRight,
                 bool bottomLeft, bool bottomRight) {
    juce::Path p;
    p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius, topLeft, topRight,
                          bottomLeft, bottomRight);
    g.fillPath(p);
}

// The match row's line: what this computer remembers (DriveMatch.h).
juce::String matchLine() {
    if (const auto level = driveMatch::remembered())
        return "Matched: peaks at " +
               juce::String(juce::roundToInt(*level)).replace("-", juce::String::fromUTF8("\xe2\x88\x92")) + " dB";
    return "Play a few seconds to set DRIVE";
}

// A row's line, dim, wrapped to `width`.
juce::TextLayout rowLine(const juce::String& text, float width) {
    juce::AttributedString a;
    a.append(text, font(12.0f, false), kDim);
    juce::TextLayout layout;
    layout.createLayout(a, width);
    return layout;
}

// A choice parameter's values without what is in brackets: "Normal (88-96 kHz)" reads Normal.
juce::StringArray shortNames(juce::RangedAudioParameter& choice) {
    juce::StringArray names;
    for (const auto& s : choice.getAllValueStrings()) names.add(s.upToFirstOccurrenceOf(" (", false, false));
    return names;
}
}  // namespace

// ---- a card

void paintCard(juce::Graphics& g, juce::Rectangle<int> card) {
    g.setColour(kInk);
    g.fillRoundedRectangle(card.toFloat(), kCardRadius);
}

void paintCardRule(juce::Graphics& g, juce::Rectangle<int> rule) {
    g.setColour(kCardRule);
    g.fillRect(rule);
}

void paintCaption(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text) {
    g.setColour(kDim);
    g.setFont(font(12.0f, false));
    g.drawText(text, area.withTrimmedLeft(2), juce::Justification::centredLeft, true);
}

// ---- a switch

Switch::Switch(const juce::String& name) : juce::Button(name) { setClickingTogglesState(true); }

void Switch::paintButton(juce::Graphics& g, bool over, bool) {
    if (!isEnabled()) g.beginTransparencyLayer(0.35f);
    auto r = getLocalBounds().toFloat().reduced(12.0f, 0.0f);
    const auto track = r.removeFromRight(30.0f).withSizeKeepingCentre(30.0f, 18.0f);
    const bool on = getToggleState();
    g.setColour(on ? (over ? kAmber.brighter(0.12f) : kAmber) : (over ? kLine.brighter(0.15f) : kLine));
    g.fillRoundedRectangle(track, 9.0f);
    const auto knob = (on ? track.withTrimmedLeft(12.0f) : track.withTrimmedRight(12.0f)).reduced(2.0f);
    g.setColour(on ? kInk : kDim);
    g.fillEllipse(knob);
    g.setColour(kText);
    g.setFont(font(13.5f, true));
    g.drawText(getButtonText(), r.withTrimmedRight(8.0f), juce::Justification::centredLeft, true);
    if (!isEnabled()) g.endTransparencyLayer();
}

// ---- a card's bottom button

CardButton::CardButton(const juce::String& name, bool left, bool right)
    : juce::Button(name), roundLeft(left), roundRight(right) {}

void CardButton::paintButton(juce::Graphics& g, bool over, bool down) {
    if (!isEnabled()) g.beginTransparencyLayer(0.35f);
    const bool on = getToggleState();
    if (on || over || down) {
        g.setColour(on ? kAmber : down ? kHover.darker(0.15f) : kHover);
        fillCorners(g, getLocalBounds().toFloat(), kCardRadius, false, false, roundLeft, roundRight);
    }
    g.setColour(on ? kInk : kText);
    g.setFont(font(13.0f, on));
    g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    if (!isEnabled()) g.endTransparencyLayer();
}

// ---- segments

Segments::Segments(juce::RangedAudioParameter& choice, const juce::StringArray& labels)
    : attachment(choice, [this](float index) { select(juce::roundToInt(index)); }) {
    for (int k = 0; k < labels.size(); ++k) {
        auto* s = segments.add(new Segment(labels[k]));
        s->onClick = [this, k] { attachment.setValueAsCompleteGesture((float)k); };
        addAndMakeVisible(s);
    }
    attachment.sendInitialUpdate();
}

void Segments::setTooltip(const juce::String& tip) {
    for (auto* s : segments) s->setTooltip(tip);
}

void Segments::select(int index) {
    for (int k = 0; k < segments.size(); ++k) segments[k]->setToggleState(k == index, juce::dontSendNotification);
}

void Segments::paint(juce::Graphics& g) {
    g.setColour(kLine);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 7.0f, 1.0f);
}

void Segments::resized() {
    auto r = getLocalBounds().reduced(3);
    const int gap = 2, n = segments.size();
    if (n == 0) return;
    const int w = (r.getWidth() - gap * (n - 1)) / n;
    for (int k = 0; k < n; ++k) {
        segments[k]->setBounds(k == n - 1 ? r : r.removeFromLeft(w));
        r.removeFromLeft(gap);
    }
}

void Segments::Segment::paintButton(juce::Graphics& g, bool over, bool down) {
    const bool on = getToggleState();
    if (on || over || down) {
        g.setColour(on ? kAmber : down ? kHover.darker(0.15f) : kHover);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 5.0f);
    }
    g.setColour(on ? kInk : kText);
    g.setFont(font(13.0f, true));
    g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred, false);
}

// ---- a row

SettingsRow::SettingsRow(juce::Path i, const juce::String& title, const juce::String& l)
    : juce::Button(title), icon(std::move(i)), line(l) {}

void SettingsRow::setValue(const juce::String& text) {
    value = text;
    repaint();
}

void SettingsRow::setCorners(bool top, bool bottom) {
    roundTop = top;
    roundBottom = bottom;
}

juce::Rectangle<float> SettingsRow::textArea(juce::Rectangle<float> r) const {
    float right = 14.0f + 8.0f;
    if (value.isNotEmpty()) right += std::ceil(textWidth(font(12.0f, false), value)) + 8.0f;
    return r.reduced(12.0f, 0.0f).withTrimmedLeft(16.0f + 12.0f).withTrimmedRight(right);
}

int SettingsRow::heightFor(int width) const {
    if (line.isEmpty()) return kHeight;
    const auto area = textArea({0.0f, 0.0f, (float)width, 100.0f});
    return 10 + 18 + 2 + (int)std::ceil(rowLine(line, area.getWidth()).getHeight()) + 10;
}

void SettingsRow::paintButton(juce::Graphics& g, bool over, bool down) {
    auto r = getLocalBounds().toFloat();
    if (over || down) {
        g.setColour(down ? kHover.darker(0.15f) : kHover);
        fillCorners(g, r, kCardRadius, roundTop, roundTop, roundBottom, roundBottom);
    }
    const auto area = textArea(r);
    r.reduce(12.0f, 0.0f);
    g.setColour(kDim);
    icons::stroke(g, icon, r.removeFromLeft(16.0f).withSizeKeepingCentre(16.0f, 16.0f));
    icons::stroke(g, icons::chevron(), r.removeFromRight(14.0f).withSizeKeepingCentre(14.0f, 14.0f));
    if (value.isNotEmpty()) {
        r.removeFromRight(8.0f);
        g.setFont(font(12.0f, false));
        g.drawText(value, r, juce::Justification::centredRight, false);
    }
    g.setColour(kText);
    g.setFont(font(13.5f, true));
    if (line.isEmpty()) {
        g.drawText(getButtonText(), area, juce::Justification::centredLeft, true);
        return;
    }
    auto t = area.withTrimmedTop(10.0f);
    g.drawText(getButtonText(), t.removeFromTop(18.0f), juce::Justification::centredLeft, true);
    t.removeFromTop(2.0f);
    rowLine(line, t.getWidth()).draw(g, t);
}

// ---- a notice

Notice::Notice(juce::Path i, const juce::String& action, const juce::String& url) : icon(std::move(i)), button(action) {
    button.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
    button.setTooltip(url);
    button.onClick = [url] { juce::URL(url).launchInDefaultBrowser(); };
    addAndMakeVisible(button);
}

void Notice::setText(const juce::String& t, const juce::String& l, bool isLit) {
    title = t;
    line = l;
    lit = isLit;
    repaint();
}

void Notice::paint(juce::Graphics& g) {
    paintGlassPanel(g, getLocalBounds().toFloat());

    auto r = getLocalBounds().toFloat().reduced(12.0f, 10.0f);
    r.setRight((float)button.getX() - 10.0f);
    if (!icon.isEmpty()) {
        g.setColour(kAmber);
        icons::stroke(g, icon, r.removeFromLeft(18.0f).withSizeKeepingCentre(18.0f, 18.0f), 1.5f);
        r.removeFromLeft(10.0f);
    }
    g.setColour(lit ? kAmber : kText);
    g.setFont(font(13.0f, true));
    if (line.isEmpty()) {
        g.drawText(title, r, juce::Justification::centredLeft, true);
        return;
    }
    g.drawText(title, r.removeFromTop(18.0f), juce::Justification::centredLeft, true);
    r.removeFromTop(2.0f);
    g.setColour(kDim);
    g.setFont(font(12.0f, false));
    g.drawText(line, r.removeFromTop(16.0f), juce::Justification::centredLeft, true);
}

void Notice::resized() {
    const int w = juce::roundToInt(textWidth(font(13.0f, true), button.getButtonText())) + 28;
    button.setBounds(getLocalBounds().reduced(12, 0).removeFromRight(w).withSizeKeepingCentre(w, 28));
}

// ---- the callout

SettingsCallout::SettingsCallout(juce::AudioProcessorValueTreeState& apvts, const juce::String& qualityId,
                                 CpuMeter& meter, const juce::String& lab, const juce::String& gutsTip,
                                 std::unique_ptr<juce::Component> labTop)
    : cpu(meter),
      labName(lab),
      top(std::move(labTop)),
      quality(*apvts.getParameter(qualityId), shortNames(*apvts.getParameter(qualityId))),
      match(icons::wave(), "Match DRIVE to your guitar", matchLine()),
      guts(icons::sliders(), "Guts"),
      about(icons::info(), "About " + lab),
      update({}, "Download", juce::String(UpdateCheck::kReleases) + "/latest"),
      support(icons::cup(), "Support", kKofi) {
    if (top != nullptr) addAndMakeVisible(*top);

    qualityLabel.setText("Quality", juce::dontSendNotification);
    qualityLabel.setFont(font(13.5f, true));
    qualityLabel.setJustificationType(juce::Justification::centredLeft);
    dimLabel(cpuLabel, 12.0f);
    cpuLabel.setJustificationType(juce::Justification::centredRight);
    cpuLabel.setMinimumHorizontalScale(0.75f);
    cpuLabel.setTooltip("How much of the time the audio allows this instance takes to run (on one core). "
                        "Quality is what changes it most.");
    for (auto* l : {&qualityLabel, &cpuLabel}) l->setBorderSize({});
    cpu.hold(true);  // timed only while the callout is open

    const juce::String qualityTip = "How fast the circuit runs inside the plugin. High (176-192 kHz) is the most "
                                    "faithful, with the least harshness when driven hard. Normal (88-96 kHz) uses "
                                    "less CPU: pick it for many instances or a busy machine.";
    quality.setTooltip(qualityTip);
    qualityLabel.setTooltip(qualityTip);

    match.setTooltip("Play for a few seconds: DRIVE is set so your guitar hits the circuit like the pickup SOURCE "
                     "names. Also from IN on the display.");
    match.setCorners(false, true);
    guts.setTooltip(gutsTip);
    guts.setCorners(true, false);
    about.setTooltip("Version, updates, links, and how to support PedalLab");
    about.setValue(UpdateCheck::current());
    about.setCorners(false, true);
    // The callout is modal: left open, it blocks the Guts window's close button (JUCE ignores a
    // window manager close for a window blocked by a modal component). So each row closes it first.
    for (auto [row, open] : {std::pair{&match, &onMatch}, {&guts, &onGuts}, {&about, &onAbout}})
        row->onClick = [this, open = open] {
            const auto then = *open;
            close();
            if (then) then();
        };
    support.setText("Enjoying PedalLab?", "Support it on Ko-fi", false);

    for (auto* c :
         std::initializer_list<juce::Component*>{&qualityLabel, &cpuLabel, &quality, &match, &guts, &about})
        addAndMakeVisible(c);
    addChildComponent(update);
    addChildComponent(support);

    showUpdates();
    startTimer(330);  // a few times a second: readable, not flickering
    timerCallback();
}

SettingsCallout::~SettingsCallout() { cpu.hold(false); }

void SettingsCallout::close() { dismissCallout(*this); }

void SettingsCallout::showUpdates() {
    shownState = updates->state();
    using S = UpdateCheck::State;
    update.setText("PedalLab " + updates->latest() + " is out", "You have " + UpdateCheck::current(), true);
    // one notice at a time: a newer release over support
    update.setVisible(shownState == S::available);
    support.setVisible(!update.isVisible());
    setSize(kWidth, heightNeeded());  // the CallOutBox follows
    resized();
}

int SettingsCallout::heightNeeded() const {
    const int w = kWidth - 2 * kPad;
    int h = 14;
    if (top != nullptr) h += top->getHeight() + kGroupGap;
    h += kCaptionHeight + kCaptionGap + kQualityRow + 1 + match.heightFor(w);         // Sound
    h += kGroupGap + kCaptionHeight + kCaptionGap + 2 * SettingsRow::kHeight + 1;    // the lab
    h += 10 + (update.isVisible() ? update.height() : support.height()) + kPad;
    return h;
}

void SettingsCallout::resized() {
    const int w = getWidth() - 2 * kPad;
    int y = 14;
    if (top != nullptr) {
        top->setBounds(kPad, y, w, top->getHeight());
        y += top->getHeight() + kGroupGap;
    }

    soundCaption = {kPad, y, w, kCaptionHeight};
    cpuLabel.setBounds(soundCaption.withTrimmedLeft(w / 2).withTrimmedRight(2));
    y += kCaptionHeight + kCaptionGap;
    const int matchHeight = match.heightFor(w);
    soundCard = {kPad, y, w, kQualityRow + 1 + matchHeight};
    constexpr int segmentsWidth = 168, segmentsHeight = 30;
    quality.setBounds(kPad + w - 8 - segmentsWidth, y + (kQualityRow - segmentsHeight) / 2, segmentsWidth,
                      segmentsHeight);
    qualityLabel.setBounds(kPad + 12, y, quality.getX() - kPad - 24, kQualityRow);
    y += kQualityRow + 1;
    match.setBounds(kPad, y, w, matchHeight);
    y += matchHeight + kGroupGap;

    labCaption = {kPad, y, w, kCaptionHeight};
    y += kCaptionHeight + kCaptionGap;
    labCard = {kPad, y, w, 2 * SettingsRow::kHeight + 1};
    guts.setBounds(kPad, y, w, SettingsRow::kHeight);
    about.setBounds(kPad, y + SettingsRow::kHeight + 1, w, SettingsRow::kHeight);
    y = labCard.getBottom();

    y += 10;
    update.setBounds(kPad, y, w, update.height());
    support.setBounds(kPad, y, w, support.height());
}

void SettingsCallout::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    paintCaption(g, soundCaption, "Sound");
    paintCard(g, soundCard);
    paintCardRule(g, soundCard.withTop(soundCard.getY() + kQualityRow).withHeight(1));
    paintCaption(g, labCaption, labName);
    paintCard(g, labCard);
    paintCardRule(g, labCard.withTop(labCard.getY() + SettingsRow::kHeight).withHeight(1));
}

void SettingsCallout::timerCallback() {
    cpuLabel.setText("CPU " + juce::String(cpu.load() * 100.0, 1) + " %", juce::dontSendNotification);
    if (updates->state() != shownState) showUpdates();
}

}  // namespace ui
