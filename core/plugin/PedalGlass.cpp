#include "PedalGlass.h"

#include <cmath>

#include "Icons.h"
#include "Theme.h"

namespace ui {

namespace {
const juce::Colour kTrack{0xff1d1b19};  // the bar's groove on the glass
constexpr int kFrameRate = 30;
}  // namespace

// ---- Invert

PedalGlass::Toggle::Toggle() : juce::Button("Invert") {
    setClickingTogglesState(true);
    setTooltip("Swap heel and toe, for pedals that send the reverse direction.");
}

int PedalGlass::Toggle::widthNeeded() const {
    return 7 + 12 + 5 + juce::roundToInt(std::ceil(textWidth(font(10.0f, true, 0.12f), "INVERT"))) + 14;
}

void PedalGlass::Toggle::paintButton(juce::Graphics& g, bool over, bool) {
    if (!isEnabled()) g.beginTransparencyLayer(0.35f);
    const bool on = getToggleState();
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(on ? kAmber : over ? kBrass : kGlassEdge);
    g.drawRoundedRectangle(r, 4.0f, 1.0f);
    g.setColour(on || over ? kAmber : kBrass);
    auto inside = r.reduced(7.0f, 0.0f);
    icons::stroke(g, icons::swap(), inside.removeFromLeft(12.0f).withSizeKeepingCentre(12.0f, 12.0f));
    inside.removeFromLeft(5.0f);
    g.setFont(font(10.0f, true, 0.12f));
    g.drawText("INVERT", inside, juce::Justification::centredLeft, false);
    if (!isEnabled()) g.endTransparencyLayer();
}

// ---- the glass

PedalGlass::PedalGlass(PedalSetup& p, juce::AudioProcessorValueTreeState& apvts) : pedal(p) {
    invertAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, params::id::invert,
                                                                                      invert);
    addChildComponent(invert);
    setSize(268, kHeight);
    startTimerHz(kFrameRate);
    timerCallback();
}

void PedalGlass::note(const juce::String& line) {
    noteLine = line;
    noteTicks = 3 * kFrameRate;
    repaint();
}

void PedalGlass::resized() {
    const int w = invert.widthNeeded();
    invert.setBounds(getWidth() - 12 - w, 12, w, 22);
}

void PedalGlass::timerCallback() {
    if (noteTicks > 0 && --noteTicks == 0) {
        noteLine.clear();
        repaint();
    }
    if (const auto now = pedal.shown(); now != shown) {
        shown = now;
        repaint();
    }
    // Invert once there is a pedal to flip (or, dimmed, while disconnected): not while waiting for
    // one, which leaves WAITING FOR YOUR PEDAL the whole line.
    invert.setVisible(shown.lit || !pedal.isConnected());
    invert.setEnabled(pedal.isConnected());
}

void PedalGlass::paint(juce::Graphics& g) {
    const bool connected = pedal.isConnected();
    if (!connected) g.beginTransparencyLayer(0.45f);
    paintGlassPanel(g, getLocalBounds().toFloat());
    auto r = getLocalBounds().toFloat().reduced(12.0f);

    // what it listens to, lit once known
    auto header = r.removeFromTop(22.0f);
    if (invert.isVisible()) header.removeFromRight((float)invert.getWidth() + 8.0f);
    g.setFont(font(13.0f, true, 0.1f));
    if (shown.lit) {  // the glow under lit text, as the display's
        g.setColour(kAmber.withAlpha(0.25f));
        for (const auto& d : {juce::Point<float>(-1.0f, 0.0f), {1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 1.0f}})
            g.drawText(shown.what, header + d, juce::Justification::centredLeft, true);
    }
    g.setColour(shown.lit ? kAmber : kBrass);
    g.drawText(shown.what, header, juce::Justification::centredLeft, true);

    // where the pedal is, heel to toe
    r.removeFromTop(10.0f);
    const auto track = r.removeFromTop(8.0f);
    g.setColour(kTrack);
    g.fillRoundedRectangle(track, 4.0f);
    g.setColour(kGlassEdge);
    g.drawRoundedRectangle(track.reduced(0.5f), 4.0f, 1.0f);
    if (shown.position >= 0.0f) {
        const float x = track.getX() + track.getWidth() * juce::jlimit(0.0f, 1.0f, shown.position);
        g.setColour(kAmber);
        g.fillRoundedRectangle(track.withRight(juce::jmax(track.getX() + 3.0f, x)), 3.0f);
        g.setColour(kText);
        g.fillRect(juce::Rectangle<float>(x - 1.0f, track.getY() - 3.0f, 2.0f, track.getHeight() + 6.0f));
    }

    // its ends, and its range (or a note)
    r.removeFromTop(6.0f);
    const auto labels = r.removeFromTop(12.0f);
    g.setColour(kBrass);
    g.setFont(font(10.0f, true, 0.12f));
    g.drawText("HEEL", labels, juce::Justification::centredLeft, false);
    g.drawText("TOE", labels, juce::Justification::centredRight, false);
    g.setColour(noteLine.isNotEmpty() ? kAmber : kBrass);
    g.drawText(noteLine.isNotEmpty() ? noteLine : shown.range, labels.reduced(36.0f, 0.0f),
               juce::Justification::centred, true);
    if (!connected) g.endTransparencyLayer();
}

}  // namespace ui
