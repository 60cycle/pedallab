#include "Settings.h"

#include "Icons.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr const char* kKofi = "https://ko-fi.com/patrickiel";
}

// ---- a row

SettingsRow::SettingsRow(juce::Path i, const juce::String& title) : juce::Button(title), icon(std::move(i)) {}

void SettingsRow::setLine(const juce::String& l) {
    if (l == line) return;
    line = l;
    repaint();
}

void SettingsRow::paintButton(juce::Graphics& g, bool over, bool) {
    auto r = getLocalBounds().toFloat();
    if (over) {
        g.setColour(kHover);
        g.fillRoundedRectangle(r, 4.0f);
    }
    r.reduce(8.0f, 8.0f);
    g.setColour(kDim);
    icons::stroke(g, icon, r.removeFromLeft(16.0f).withSizeKeepingCentre(16.0f, 16.0f));
    icons::stroke(g, icons::chevron(), r.removeFromRight(14.0f).withSizeKeepingCentre(14.0f, 14.0f));
    r.removeFromLeft(12.0f);
    r.removeFromRight(8.0f);
    g.setColour(kText);
    g.setFont(font(13.5f, true));
    g.drawText(getButtonText(), r.removeFromTop(18.0f), juce::Justification::centredLeft, true);
    r.removeFromTop(2.0f);
    g.setColour(kDim);
    g.setFont(font(12.0f, false));
    g.drawText(line, r.removeFromTop(16.0f), juce::Justification::centredLeft, true);
}

// ---- a notice

Notice::Notice(juce::Path i, const juce::String& action, const juce::String& url) : icon(std::move(i)), button(action) {
    styleButton(button);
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
    const auto glass = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(kScreen);
    g.fillRoundedRectangle(glass, 6.0f);
    g.setColour(kGlassEdge);
    g.drawRoundedRectangle(glass, 6.0f, 1.0f);

    auto r = getLocalBounds().toFloat().reduced(12.0f, 10.0f);
    r.setRight((float)button.getX() - 10.0f);
    if (!icon.isEmpty()) {
        g.setColour(kAmber);
        icons::stroke(g, icon, r.removeFromLeft(18.0f).withSizeKeepingCentre(18.0f, 18.0f), 1.5f);
        r.removeFromLeft(10.0f);
    }
    g.setColour(lit ? kAmber : kText);
    g.setFont(font(13.0f, true));
    g.drawText(title, r.removeFromTop(18.0f), juce::Justification::centredLeft, true);
    r.removeFromTop(2.0f);
    g.setColour(kDim);
    g.setFont(font(12.0f, false));
    g.drawText(line, r.removeFromTop(16.0f), juce::Justification::centredLeft, true);
}

void Notice::resized() {
    const int w = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(15.0f, false), button.getButtonText())) + 26;
    button.setBounds(getLocalBounds().reduced(12, 0).removeFromRight(w).withSizeKeepingCentre(w, 28));
}

// ---- the callout

SettingsCallout::SettingsCallout(juce::AudioProcessorValueTreeState& apvts, const juce::String& qualityId,
                                 CpuMeter& meter, const juce::String& labName, const juce::String& gutsTip,
                                 std::unique_ptr<juce::Component> labTop)
    : cpu(meter),
      top(std::move(labTop)),
      guts(icons::sliders(), "Guts"),
      about(icons::info(), "About " + labName),
      update({}, "Download", juce::String(UpdateCheck::kReleases) + "/latest"),
      support(icons::cup(), "Support", kKofi) {
    if (top != nullptr) addAndMakeVisible(*top);

    qualityLabel.setText("Quality", juce::dontSendNotification);
    qualityLabel.setFont(font(14.0f, true));
    qualityLabel.setColour(juce::Label::textColourId, kText);
    cpuLabel.setFont(font(12.5f, false));
    cpuLabel.setColour(juce::Label::textColourId, kDim);
    cpuLabel.setMinimumHorizontalScale(0.75f);
    cpuLabel.setTooltip("How much of the time the audio allows this instance takes to run (on one core). "
                        "Quality is what changes it most.");
    // On one baseline: both sit on the row's bottom.
    qualityLabel.setJustificationType(juce::Justification::bottomLeft);
    cpuLabel.setJustificationType(juce::Justification::bottomRight);
    for (auto* l : {&qualityLabel, &cpuLabel}) l->setBorderSize({});
    cpu.hold(true);  // timed only while the callout is open

    quality.addItemList(apvts.getParameter(qualityId)->getAllValueStrings(), 1);
    quality.setColour(juce::ComboBox::backgroundColourId, kInk);
    quality.setColour(juce::ComboBox::textColourId, kText);
    quality.setColour(juce::ComboBox::arrowColourId, kAmber);
    quality.setColour(juce::ComboBox::outlineColourId, kLine);
    const juce::String qualityTip = "How fast the circuit runs inside the plugin. High is the most faithful, with the "
                                    "least harshness when driven hard. Normal uses less CPU: pick it for many "
                                    "instances or a busy machine.";
    quality.setTooltip(qualityTip);
    qualityLabel.setTooltip(qualityTip);
    qualityAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, qualityId, quality);

    guts.setLine("The circuit's parts, to dial in by ear");
    guts.setTooltip(gutsTip);
    // The callout is modal: left open, it blocks the Guts window's close button (JUCE ignores a
    // window manager close for a window blocked by a modal component). So each row closes it first.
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
    support.setText("Enjoying PedalLab?", "It's free. Support it on Ko-fi.", false);

    for (auto* c : std::initializer_list<juce::Component*>{&qualityLabel, &cpuLabel, &quality, &guts, &about, &support})
        addAndMakeVisible(c);
    addChildComponent(update);

    updates->request();
    showUpdates();
    startTimer(330);  // a few times a second: readable, not flickering
    timerCallback();
}

SettingsCallout::~SettingsCallout() { cpu.hold(false); }

void SettingsCallout::close() {
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();  // async
}

void SettingsCallout::showUpdates() {
    shownState = updates->state();
    const auto version = "Version " + UpdateCheck::current();
    using S = UpdateCheck::State;
    about.setLine(shownState == S::checking   ? version + juce::String::fromUTF8(" · checking for updates…")
                  : shownState == S::upToDate ? version + juce::String::fromUTF8(" · up to date")
                  : shownState == S::failed   ? version + juce::String::fromUTF8(" · couldn't check for updates")
                                              : version + ", links, support");
    update.setText("PedalLab " + updates->latest() + " is out", "You have " + UpdateCheck::current(), true);
    update.setVisible(shownState == S::available);
    setSize(kWidth, heightNeeded());  // the CallOutBox follows
    resized();
}

int SettingsCallout::heightNeeded() const {
    int h = kPad;
    if (top != nullptr) h += top->getHeight() + 2 * kPad + 1;
    h += 20 + 8 + 32;                                // Quality, its box
    h += kPad + 1 + 8 + 2 * SettingsRow::kHeight;    // the rule, the rows
    if (update.isVisible()) h += 8 + Notice::kHeight;
    h += 8 + Notice::kHeight + kPad;                 // support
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
    place(guts, SettingsRow::kHeight, kPad - 8, w + 16);
    place(about, SettingsRow::kHeight, kPad - 8, w + 16);
    if (update.isVisible()) {
        y += 8;
        place(update, Notice::kHeight);
    }
    y += 8;
    place(support, Notice::kHeight);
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
