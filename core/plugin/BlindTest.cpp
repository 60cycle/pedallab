#include "BlindTest.h"

#include <algorithm>

#include "Theme.h"

namespace ui {

namespace {
const juce::Colour kCard{0xff1a1a1b};
constexpr float kCardW = 520.0f, kListenH = 458.0f, kRevealH = 312.0f;
}  // namespace

BlindVeil::BlindVeil(BlindTest& t, LabProcessor& l) : test(t), lab(l), slots(l.presets().slots()) {}

void BlindVeil::cover(const juce::Image& pedal) {
    // A sixteenth of the size, drawn back at full size: nothing on it reads.
    if (!pedal.isValid()) blurred = {};
    else
        blurred = pedal.rescaled(juce::jmax(1, pedal.getWidth() / 16), juce::jmax(1, pedal.getHeight() / 16),
                                 juce::Graphics::highResamplingQuality);
    repaint();
}

float BlindVeil::scale() const {
    return juce::jmin(1.0f, ((float)getWidth() - 32.0f) / kCardW, ((float)getHeight() - 32.0f) / kListenH);
}

juce::Rectangle<float> BlindVeil::card() const {
    const float s = scale();
    return getLocalBounds().toFloat().withSizeKeepingCentre(kCardW * s, (test.revealed ? kRevealH : kListenH) * s);
}

// In card units (520 wide), then in the veil's.
juce::Rectangle<float> BlindVeil::area(Hit h) const {
    juce::Rectangle<float> r;
    switch (h) {
        case Hit::x: r = {100, 70, 150, 150}; break;
        case Hit::y: r = {270, 70, 150, 150}; break;
        case Hit::preferX: r = {40, 330, 215, 40}; break;
        case Hit::preferY: r = {265, 330, 215, 40}; break;
        case Hit::reveal: r = {380, 392, 100, 32}; break;
        case Hit::again: r = {40, 238, 215, 40}; break;
        case Hit::done: r = {265, 238, 215, 40}; break;
        case Hit::none: return {};
    }
    const auto c = card();
    return (r * scale()).translated(c.getX(), c.getY());
}

BlindVeil::Hit BlindVeil::hitAt(juce::Point<float> p) const {
    for (auto h : {Hit::x, Hit::y, Hit::preferX, Hit::preferY, Hit::reveal, Hit::again, Hit::done}) {
        const bool shown = test.revealed == (h == Hit::again || h == Hit::done);
        if (shown && area(h).contains(p)) return h;
    }
    return Hit::none;
}

void BlindVeil::mouseMove(const juce::MouseEvent& e) {
    const auto h = hitAt(e.position);
    if (h != hover) {
        hover = h;
        setMouseCursor(h == Hit::none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
        repaint();
    }
}

void BlindVeil::mouseExit(const juce::MouseEvent&) {
    hover = Hit::none;
    repaint();
}

void BlindVeil::mouseUp(const juce::MouseEvent& e) {
    if (!e.mouseWasClicked()) return;
    switch (hitAt(e.position)) {
        case Hit::x: play(0); break;
        case Hit::y: play(1); break;
        case Hit::preferX: prefer(0); break;
        case Hit::preferY: prefer(1); break;
        case Hit::reveal: reveal(); break;
        case Hit::again: again(); break;
        case Hit::done: done(); break;
        case Hit::none: return;
    }
    hover = hitAt(e.position);
}

void BlindVeil::play(int xy) { slots.select(test.slotFor(xy)); changed(); }
void BlindVeil::prefer(int xy) { test.prefer(xy); changed(); }
void BlindVeil::reveal() { test.revealed = true; changed(); }
void BlindVeil::again() { test.start(); changed(); }
void BlindVeil::done() { test.on = false; changed(); }

void BlindVeil::changed() {
    if (onChanged) onChanged();
    repaint();
}

juce::String BlindVeil::resultLine() const {
    const int n = (int)test.picks.size();
    const int a = (int)std::count(test.picks.begin(), test.picks.end(), 0);
    if (n == 0) return "No picks made";
    if (2 * a == n) return "A tie: " + juce::String(a) + (a == 1 ? " pick each" : " picks each");
    const auto picks = juce::String(n) + (n == 1 ? " pick" : " picks");
    const auto won = juce::String(2 * a > n ? "A" : "B");
    return "You preferred " + won + ", " + juce::String(juce::jmax(a, n - a)) + " of " + picks;
}

void BlindVeil::button(juce::Graphics& g, Hit h, const juce::String& text, bool primary) const {
    const auto r = area(h);
    const float s = scale();
    g.setColour(primary ? (hover == h ? kAmber.brighter(0.15f) : kAmber) : (hover == h ? kHover : kRaised));
    g.fillRoundedRectangle(r, 6.0f * s);
    if (!primary) {
        g.setColour(kLine);
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f * s, 1.0f);
    }
    g.setColour(primary ? kInk : kText);
    g.setFont(font(13.0f * s, true));
    g.drawText(text, r, juce::Justification::centred);
}

void BlindVeil::paint(juce::Graphics& g) {
    const float s = scale();
    if (blurred.isValid()) {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(blurred, getLocalBounds().toFloat());
    }
    g.fillAll(kScreen.withAlpha(0.6f));

    const auto c = card();
    juce::Path outline;
    outline.addRoundedRectangle(c, 12.0f * s);
    const juce::DropShadow shadow(juce::Colours::black.withAlpha(0.6f), juce::roundToInt(40.0f * s),
                                  {0, juce::roundToInt(16.0f * s)});
    shadow.drawForPath(g, outline);
    g.setColour(kCard);
    g.fillPath(outline);
    g.setColour(kLine);
    g.strokePath(outline, juce::PathStrokeType(1.0f));
    auto in = [&](float x, float y, float w, float h) {  // card units
        return juce::Rectangle<float>(x, y, w, h) * s + c.getPosition();
    };

    if (test.revealed) {
        g.setColour(kAmber);
        g.setFont(font(11.0f * s, true, 0.2f));
        g.drawText("REVEALED", in(0, 34, kCardW, 14), juce::Justification::centred);
        g.setColour(kText);
        g.setFont(font(22.0f * s, true));
        g.drawText(resultLine(), in(20, 64, kCardW - 40, 32), juce::Justification::centred);
        const int n = (int)test.picks.size(), a = (int)std::count(test.picks.begin(), test.picks.end(), 0);
        const int won = 2 * a > n ? 0 : 2 * a < n ? 1 : -1;  // none on a tie
        for (int i = 0; i < 2; ++i) {
            const auto row = in(40, 120.0f + 52.0f * (float)i, 440, 44);
            const auto slot = slots.slot(i);
            const bool preferred = i == won;
            g.setColour(kScreen);
            g.fillRoundedRectangle(row, 6.0f * s);
            if (preferred) {
                g.setColour(kAmber.withAlpha(0.08f));
                g.fillRoundedRectangle(row, 6.0f * s);
                g.setColour(kAmber);
                g.drawRoundedRectangle(row.reduced(0.75f * s), 6.0f * s, 1.5f * s);
            }
            const auto letter = in(52, 130.0f + 52.0f * (float)i, 24, 24);
            g.setColour(preferred ? kAmber : kHover);
            g.fillRoundedRectangle(letter, 4.0f * s);
            g.setColour(preferred ? kInk : kText);
            g.setFont(font(13.0f * s, true));
            g.drawText(i == 0 ? "A" : "B", letter, juce::Justification::centred);
            const auto name =
                (slot.name.isEmpty() ? juce::String("No preset") : slot.name) + (slot.edited ? " (edited)" : "");
            g.setColour(preferred ? kAmber : kText);
            g.setFont(font(14.0f * s, preferred));
            g.drawText(name, in(88, 120.0f + 52.0f * (float)i, 260, 44), juce::Justification::centredLeft, true);
            g.setColour(kDim);
            g.setFont(font(11.0f * s, true, 0.12f));
            g.drawText(lab.modelName(slot.model).toUpperCase(), in(300, 120.0f + 52.0f * (float)i, 168, 44),
                       juce::Justification::centredRight, true);
        }
        button(g, Hit::again, "Listen again", false);
        button(g, Hit::done, "Done", true);
        return;
    }

    g.setFont(font(11.0f * s, true, 0.2f));
    g.setColour(kAmber);
    g.drawText("LISTENING BLIND", in(0, 34, 300, 14), juce::Justification::centredRight);
    g.setColour(kDim);
    const auto round = "ROUND " + juce::String((int)test.picks.size() + 1);
    g.drawText(round, in(316, 34, 200, 14), juce::Justification::centredLeft);

    for (int i = 0; i < 2; ++i) {
        const auto h = i == 0 ? Hit::x : Hit::y;
        const auto r = area(h);
        const bool playing = slots.active() == test.slotFor(i);
        g.setColour(kScreen);
        g.fillRoundedRectangle(r, 12.0f * s);
        g.setColour(playing ? kAmber : hover == h ? kDim : kLine);
        g.drawRoundedRectangle(r.reduced(1.0f * s), 12.0f * s, 2.0f * s);
        g.setColour(playing ? kAmber : kText);
        g.setFont(font(64.0f * s, true));
        g.drawText(i == 0 ? "X" : "Y", r.withTrimmedBottom(26.0f * s), juce::Justification::centred);
        g.setColour(playing ? kAmber : kDim);
        g.setFont(font(11.0f * s, true, 0.14f));
        g.drawText(playing ? "PLAYING" : "CLICK TO PLAY", r.withTrimmedTop(100.0f * s).withTrimmedBottom(22.0f * s),
                   juce::Justification::centred);
    }
    g.setColour(kText.withAlpha(0.85f));
    g.setFont(font(14.0f * s, false));
    g.drawFittedText("X and Y are your A and B in a random order, shuffled after every pick. The knobs, the display "
                     "and the preset stay hidden; both slots are level-matched.",
                     in(40, 242, 440, 66).toNearestInt(), juce::Justification::centred, 3, 1.0f);
    button(g, Hit::preferX, "I prefer X", false);
    button(g, Hit::preferY, "I prefer Y", false);
    const int n = (int)test.picks.size();
    g.setColour(kDim);
    g.setFont(font(13.0f * s, false));
    g.drawText(n == 0 ? juce::String("No picks yet") : juce::String(n) + (n == 1 ? " pick so far" : " picks so far"),
               in(40, 392, 300, 32), juce::Justification::centredLeft);
    const auto reveal = area(Hit::reveal);
    g.setColour(hover == Hit::reveal ? kAmber.withAlpha(0.15f) : juce::Colours::transparentBlack);
    g.fillRoundedRectangle(reveal, 5.0f * s);
    g.setColour(kAmber);
    g.drawRoundedRectangle(reveal.reduced(0.5f), 5.0f * s, 1.0f);
    g.setFont(font(13.0f * s, true));
    g.drawText("Reveal", reveal, juce::Justification::centred);
}

}  // namespace ui
