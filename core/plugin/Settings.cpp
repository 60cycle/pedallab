#include "Settings.h"

#include <cmath>

#include "Dialogs.h"
#include "DriveMatch.h"
#include "Icons.h"
#include "SupportAsk.h"
#include "Theme.h"

namespace ui {

// ---- a row

namespace {
// The match row's line: what this computer remembers (DriveMatch.h).
juce::String matchLine() {
    if (const auto level = driveMatch::remembered())
        return "Matched on this computer: peaks at " +
               juce::String(juce::roundToInt(*level)).replace("-", juce::String::fromUTF8("\xe2\x88\x92")) + " dB";
    return "Play a few seconds, DRIVE is set for you";
}

// A row's line, dim, wrapped to `width`.
juce::TextLayout rowLine(const juce::String& text, float width) {
    juce::AttributedString a;
    a.append(text, font(12.0f, false), kDim);
    juce::TextLayout layout;
    layout.createLayout(a, width);
    return layout;
}
}  // namespace

SettingsRow::SettingsRow(juce::Path i, const juce::String& title, const juce::String& l)
    : juce::Button(title), icon(std::move(i)), line(l) {}

juce::Rectangle<float> SettingsRow::textArea(juce::Rectangle<float> r) const {
    return r.reduced(8.0f).withTrimmedLeft(16.0f + 12.0f).withTrimmedRight(14.0f + 8.0f);
}

int SettingsRow::heightFor(int width) const {
    if (line.isEmpty()) return kHeight;
    const auto area = textArea({0.0f, 0.0f, (float)width, 100.0f});
    return 8 + 18 + 2 + (int)std::ceil(rowLine(line, area.getWidth()).getHeight()) + 8;
}

void SettingsRow::paintButton(juce::Graphics& g, bool over, bool) {
    auto r = getLocalBounds().toFloat();
    if (over) {
        g.setColour(kHover);
        g.fillRoundedRectangle(r, 4.0f);
    }
    const auto area = textArea(r);
    r.reduce(8.0f, 8.0f);
    g.setColour(kDim);
    icons::stroke(g, icon, r.removeFromLeft(16.0f).withSizeKeepingCentre(16.0f, 16.0f));
    icons::stroke(g, icons::chevron(), r.removeFromRight(14.0f).withSizeKeepingCentre(14.0f, 14.0f));
    g.setColour(kText);
    g.setFont(font(13.5f, true));
    if (line.isEmpty()) {
        g.drawText(getButtonText(), area, juce::Justification::centredLeft, true);
        return;
    }
    auto t = area;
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
                                 CpuMeter& meter, const juce::String& labName, const juce::String& gutsTip,
                                 std::unique_ptr<juce::Component> labTop)
    : cpu(meter),
      top(std::move(labTop)),
      match(icons::wave(), "Match DRIVE to your guitar", matchLine()),
      guts(icons::sliders(), "Guts"),
      about(icons::info(), "About " + labName),
      update({}, "Download", juce::String(UpdateCheck::kReleases) + "/latest"),
      support(icons::cup(), "Support", kKofi) {
    if (top != nullptr) addAndMakeVisible(*top);

    qualityLabel.setText("Quality", juce::dontSendNotification);
    qualityLabel.setFont(font(14.0f, true));
    dimLabel(cpuLabel, 12.5f);
    cpuLabel.setMinimumHorizontalScale(0.75f);
    cpuLabel.setTooltip("How much of the time the audio allows this instance takes to run (on one core). "
                        "Quality is what changes it most.");
    // On one baseline: both sit on the row's bottom.
    qualityLabel.setJustificationType(juce::Justification::bottomLeft);
    cpuLabel.setJustificationType(juce::Justification::bottomRight);
    for (auto* l : {&qualityLabel, &cpuLabel}) l->setBorderSize({});
    cpu.hold(true);  // timed only while the callout is open

    quality.addItemList(apvts.getParameter(qualityId)->getAllValueStrings(), 1);
    const juce::String qualityTip = "How fast the circuit runs inside the plugin. High is the most faithful, with the "
                                    "least harshness when driven hard. Normal uses less CPU: pick it for many "
                                    "instances or a busy machine.";
    quality.setTooltip(qualityTip);
    qualityLabel.setTooltip(qualityTip);
    qualityAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, qualityId, quality);

    match.setTooltip("Play for a few seconds: DRIVE is set so your guitar hits the circuit like the pickup SOURCE "
                     "names. Also from IN on the display.");
    guts.setTooltip(gutsTip);
    // The callout is modal: left open, it blocks the Guts window's close button (JUCE ignores a
    // window manager close for a window blocked by a modal component). So each row closes it first.
    match.onClick = [this] {
        const auto open = onMatch;
        close();
        if (open) open();
    };
    guts.onClick = [this] {
        const auto open = onGuts;
        close();
        if (open) open();
    };
    about.setTooltip("Version, updates, links, and how to support PedalLab");
    about.onClick = [this] {
        const auto open = onAbout;
        close();
        if (open) open();
    };
    support.setText("Enjoying PedalLab?", {}, false);

    for (auto* c :
         std::initializer_list<juce::Component*>{&qualityLabel, &cpuLabel, &quality, &match, &guts, &about, &support})
        addAndMakeVisible(c);
    addChildComponent(update);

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
    update.setVisible(shownState == S::available);
    setSize(kWidth, heightNeeded());  // the CallOutBox follows
    resized();
}

int SettingsCallout::heightNeeded() const {
    int h = kPad;
    if (top != nullptr) h += top->getHeight() + 2 * kPad + 1;
    h += 20 + 8 + 32;                                // Quality, its box
    h += kPad + 1 + 8 + match.heightFor(kWidth - 2 * kPad + 16) + 2 * SettingsRow::kHeight;  // the rule, the rows
    if (update.isVisible()) h += 8 + update.height();
    h += 8 + support.height() + kPad;                // support
    return h;
}

void SettingsCallout::resized() {
    const int w = getWidth() - 2 * kPad;
    int y = kPad;
    auto place = [&](juce::Component& c, int height, int x = kPad, int width = -1) {
        c.setBounds(x, y, width < 0 ? w : width, height);
        y += height;
    };
    if (top != nullptr) {
        place(*top, top->getHeight());
        topRuleY = y + kPad;
        y = topRuleY + 1 + kPad;
    }
    qualityLabel.setBounds(kPad, y, w - 110, 20);
    cpuLabel.setBounds(kPad + w - 110, y, 110, 20);
    y += 20 + 8;
    place(quality, 32);
    ruleY = y + kPad;
    y = ruleY + 1 + 8;
    place(match, match.heightFor(w + 16), kPad - 8, w + 16);
    place(guts, SettingsRow::kHeight, kPad - 8, w + 16);
    place(about, SettingsRow::kHeight, kPad - 8, w + 16);
    if (update.isVisible()) {
        y += 8;
        place(update, update.height());
    }
    y += 8;
    place(support, support.height());
}

void SettingsCallout::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    g.setColour(kLine);
    if (top != nullptr) g.fillRect(0, topRuleY, getWidth(), 1);
    g.fillRect(0, ruleY, getWidth(), 1);
}

void SettingsCallout::timerCallback() {
    cpuLabel.setText("CPU " + juce::String(cpu.load() * 100.0, 1) + " %", juce::dontSendNotification);
    if (updates->state() != shownState) showUpdates();
}

}  // namespace ui
