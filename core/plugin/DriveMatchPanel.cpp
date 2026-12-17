#include "DriveMatchPanel.h"

#include <cmath>

#include "Dialogs.h"
#include "Theme.h"

namespace ui {

namespace {
constexpr int kButtonWidth = 84, kAgainWidth = 104, kButtonHeight = 30, kHintHeight = 32, kCells = 20;
constexpr float kFallDbPerSecond = 30.0f;  // as the display's meters

// "+17.0 dB", "−3 dB", "0 dB": a sign, so a level and a gain read apart from a setting.
juce::String dbText(float db, int decimals) {
    const float r = decimals == 0 ? std::round(db) : std::round(db * 10.0f) / 10.0f;
    const juce::String sign = r > 0.0f ? "+" : r < 0.0f ? juce::String::fromUTF8("\xe2\x88\x92") : "";
    const float size = std::abs(r);
    return sign + (decimals == 0 ? juce::String(juce::roundToInt(size)) : juce::String(size, decimals)) + " dB";
}

// Text on the glass, with the glow under lit text as the display's.
void glassText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, const juce::Font& f,
               juce::Colour c, bool glow, juce::Justification just) {
    g.setFont(f);
    if (glow) {
        g.setColour(c.withAlpha(0.25f));
        for (const auto& d : {juce::Point<float>(-1.0f, 0.0f), {1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 1.0f}})
            g.drawText(text, r + d, just, true);
    }
    g.setColour(c);
    g.drawText(text, r, just, true);
}

// A name in brass and its value lit, at the left or the right of `row`.
void readout(juce::Graphics& g, juce::Rectangle<float> row, const juce::String& name, const juce::String& value,
             bool right) {
    const auto nameFont = font(10.0f, true, 0.1f), valueFont = font(12.0f, false);
    const float nameWidth = textWidth(nameFont, name) + 5.0f, width = nameWidth + textWidth(valueFont, value) + 2.0f;
    auto r = right ? row.removeFromRight(width) : row.removeFromLeft(width);
    glassText(g, name, r.removeFromLeft(nameWidth), nameFont, kBrass, false, juce::Justification::centredLeft);
    glassText(g, value, r, valueFont, kAmber, false, juce::Justification::centredLeft);
}
}  // namespace

DriveMatchPanel::DriveMatchPanel(juce::AudioProcessorValueTreeState& a, PeakMeter& m)
    : apvts(a), meter(m), source(driveMatch::sourceOf(a)) {
    cancel.onClick = [this] { close(); };
    undoButton.onClick = [this] { undo(); };
    againButton.onClick = [this] { again(); };
    done.onClick = [this] { close(); };
    done.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
    for (auto* b : {&cancel, &undoButton, &againButton, &done}) addChildComponent(b);
    meter.take();  // what it held from before: not this playing
    lastTick = juce::Time::getMillisecondCounterHiRes();
    shownHint = hint();
    layOut();
    startTimerHz(30);
}

void DriveMatchPanel::timerCallback() {
    const double t = juce::Time::getMillisecondCounterHiRes();
    const double seconds = juce::jlimit(0.0, 0.2, (t - lastTick) / 1000.0);  // a stall counts as a frame
    lastTick = t;
    const float peak = meter.take();
    const float db = peak > 1e-5f ? juce::Decibels::gainToDecibels(peak) : -100.0f;
    shownDb = juce::jmax(db, shownDb - kFallDbPerSecond * (float)seconds);
    listener.feed(peak, seconds);
    if (listener.state() == MatchListener::State::done) {
        finish();
        return;
    }
    if (const auto now = hint(); now != shownHint) {
        shownHint = now;
        layOut();
    }
    repaint();
}

void DriveMatchPanel::finish() {
    stopTimer();
    const float level = *listener.loudestDb();
    Result r;
    r.was = driveMatch::drive(apvts);
    r.wasRemembered = driveMatch::remembered();
    r.needed = driveMatch::driveFor(level, source);
    r.set = driveMatch::setDrive(apvts, r.needed);
    const auto range = driveMatch::driveRange(apvts);
    r.capped = r.needed > range.getEnd() + 0.05f ? 1 : r.needed < range.getStart() - 0.05f ? -1 : 0;
    driveMatch::remember(level);
    result = r;
    layOut();
    if (onDriveSet) onDriveSet();
}

void DriveMatchPanel::undo() {
    if (!result) return;
    driveMatch::setDrive(apvts, result->was);
    driveMatch::remember(result->wasRemembered);
    if (onDriveSet) onDriveSet();
    close();
}

void DriveMatchPanel::again() {
    result.reset();
    listener.restart();
    meter.take();
    shownDb = -100.0f;
    lastTick = juce::Time::getMillisecondCounterHiRes();
    shownHint = hint();
    layOut();
    startTimerHz(30);
}

void DriveMatchPanel::close() {
    stopTimer();
    dismissCallout(*this);
}

juce::String DriveMatchPanel::hint() const {
    using S = MatchListener::State;
    switch (listener.state()) {
        case S::clipping: return "Your interface clips: turn its input gain down until the last cell stays dark.";
        case S::listening: return "Keep going, your loudest parts too.";
        case S::paused: return "It waits while you don't play.";
        case S::waiting:
        case S::done: break;
    }
    return listener.waited() > 4.0 ? "Nothing heard yet. Is the track armed, with input monitoring on?"
                                   : "Chords and single notes, as hard as you play. It listens only while you play.";
}

void DriveMatchPanel::layOut() {
    const auto name = driveMatch::targetName(source);
    if (!result) {
        title = "Match DRIVE to your guitar?";
        body = "Play as you usually do for a few seconds, your loudest parts too. DRIVE is then set so your guitar "
               "hits the circuit like " + name + ", as SOURCE says.";
        note.clear();
    } else {
        const auto range = driveMatch::driveRange(apvts);
        const auto& r = *result;
        if (r.capped > 0) {
            title = "DRIVE is at its maximum";
            body = "Your guitar comes in very quiet: it needs " + dbText(r.needed, 0) + ", and DRIVE stops at " +
                   dbText(range.getEnd(), 0) + ". Turn your interface's input gain up, then match again.";
        } else if (r.capped < 0) {
            title = "DRIVE is at its minimum";
            body = "Your guitar comes in hot: it needs " + dbText(r.needed, 0) + ", and DRIVE stops at " +
                   dbText(range.getStart(), 0) + ". Turn your interface's input gain down, then match again.";
        } else {
            title = "DRIVE is set to " + dbText(r.set, 1);
            const int below = juce::roundToInt(r.needed);  // the guitar under the pickup's level, in dB
            const auto where = below == 0 ? juce::String("right at ")
                                          : juce::String(std::abs(below)) + (below > 0 ? " dB below " : " dB above ");
            body = "Your guitar came in " + where + name + "'s level. " +
                   (below == 0 ? "" : "DRIVE now makes up the difference. ") +
                   "Play on, and turn it by ear from here.";
        }
        note = "Remembered on this computer: new instances of every lab start matched.";
    }

    const int w = kWidth - 2 * kPad;
    int y = kTop + 20 + 2 + (int)std::ceil(dimText(body, 13.0f).getHeight());
    glassY = y + 14;
    y = glassY + (result ? kResultGlass : kListenGlass);
    hintY = y + 8;
    y = hintY + (result ? (int)std::ceil(dimText(note, 12.0f).getHeight()) : kHintHeight);
    y += 14;

    const bool capped = result && result->capped != 0;
    cancel.setVisible(!result);
    undoButton.setVisible(result && !capped);
    againButton.setVisible(capped);
    done.setVisible(result.has_value());
    const int right = kPad + w;
    if (!result) cancel.setBounds(right - kButtonWidth, y, kButtonWidth, kButtonHeight);
    done.setBounds(right - kButtonWidth, y, kButtonWidth, kButtonHeight);
    undoButton.setBounds(done.getX() - 8 - kButtonWidth, y, kButtonWidth, kButtonHeight);
    againButton.setBounds(done.getX() - 8 - kAgainWidth, y, kAgainWidth, kButtonHeight);
    setSize(kWidth, y + kButtonHeight + kTop);  // the callout follows
    repaint();
}

juce::TextLayout DriveMatchPanel::dimText(const juce::String& text, float size) const {
    juce::AttributedString a;
    a.append(text, font(size, false), kDim);
    juce::TextLayout layout;
    layout.createLayout(a, (float)(kWidth - 2 * kPad));
    return layout;
}

void DriveMatchPanel::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    const float w = (float)(kWidth - 2 * kPad);
    g.setColour(kText);
    g.setFont(font(14.0f, true));
    g.drawText(title, kPad, kTop, (int)w, 20, juce::Justification::centredLeft, true);
    dimText(body, 13.0f).draw(g, {(float)kPad, (float)kTop + 22.0f, w, (float)(glassY - 14 - kTop - 22)});
    const juce::Rectangle<float> glass((float)kPad, (float)glassY, w, (float)(result ? kResultGlass : kListenGlass));
    paintGlassPanel(g, glass);
    if (result) paintResult(g, glass);
    else paintListening(g, glass);
    dimText(result ? note : shownHint, 12.0f).draw(g, {(float)kPad, (float)hintY, w, 48.0f});
}

void DriveMatchPanel::paintListening(juce::Graphics& g, juce::Rectangle<float> glass) const {
    using S = MatchListener::State;
    const auto state = listener.state();
    auto r = glass.reduced(12.0f);

    // what it is doing, lit while it hears playing
    const bool lit = state == S::listening;
    const juce::String head = state == S::clipping    ? "TOO HOT: IT CLIPS"
                              : state == S::listening ? "LISTENING"
                              : state == S::paused    ? "PAUSED: KEEP PLAYING"
                                                      : "WAITING FOR YOUR GUITAR";
    glassText(g, head, r.removeFromTop(18.0f), font(12.0f, true, 0.1f), lit ? kAmber : kBrass, lit,
              juce::Justification::centredLeft);
    r.removeFromTop(10.0f);

    // the level coming in, in cells as the display's meters (the last one 0 dB), and the loudest so far
    const auto cells = r.removeFromTop(9.0f);
    const float cell = (cells.getWidth() + 2.0f) / (float)kCells;
    const float litCells = (shownDb + 60.0f) / 60.0f * (float)kCells;
    for (int i = 0; i < kCells; ++i) {
        const auto c = i == kCells - 1 ? kRed : kAmber;
        g.setColour((float)i < litCells ? c : c.withAlpha(0.12f));
        g.fillRoundedRectangle(cells.getX() + cell * (float)i, cells.getY(), cell - 2.0f, cells.getHeight(), 1.5f);
    }
    const auto loudest = listener.loudestDb();
    if (loudest) {
        const float x = cells.getX() + cells.getWidth() * juce::jlimit(0.0f, 1.0f, (*loudest + 60.0f) / 60.0f);
        g.setColour(kText);
        g.fillRect(x - 1.0f, cells.getY() - 3.0f, 2.0f, cells.getHeight() + 6.0f);
    }
    r.removeFromTop(10.0f);

    // the loudest, and the DRIVE it would give
    auto row = r.removeFromTop(14.0f);
    const auto dash = juce::String::fromUTF8("–");
    const auto drive = loudest ? driveMatch::driveRange(apvts).clipValue(driveMatch::driveFor(*loudest, source)) : 0.0f;
    readout(g, row, "LOUDEST", loudest ? dbText(*loudest, 0) : dash, false);
    readout(g, row, "DRIVE", loudest ? dbText(drive, 0) : dash, true);
    r.removeFromTop(10.0f);

    // how much of the playing it needs it has heard
    const auto bar = r.removeFromTop(3.0f);
    g.setColour(kAmber.withAlpha(0.15f));
    g.fillRoundedRectangle(bar, 1.5f);
    g.setColour(kAmber);
    g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * (float)listener.progress()), 1.5f);
}

void DriveMatchPanel::paintResult(juce::Graphics& g, juce::Rectangle<float> glass) const {
    auto r = glass.reduced(12.0f);
    glassText(g, "DRIVE", r.removeFromLeft(80.0f), font(12.0f, true, 0.1f), kBrass, false,
              juce::Justification::centredLeft);
    glassText(g, dbText(result->set, 1), r.removeFromTop(28.0f), font(24.0f, true), kAmber, true,
              juce::Justification::centredRight);
    r.removeFromTop(2.0f);
    glassText(g, "WAS " + dbText(result->was, 1), r, font(10.0f, true, 0.1f), kBrass, false,
              juce::Justification::centredRight);
}

}  // namespace ui
