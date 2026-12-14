#include "Overlays.h"

#include <algorithm>
#include <cmath>

#include "Theme.h"

namespace ui {

namespace {
// The model's name and a menu arrow, or the control being turned.
void paintTopRow(juce::Graphics& g, juce::Rectangle<float> top, const DisplayState& s, juce::Colour amber,
                 juce::Colour dim) {
    if (s.showingValue) {
        glowText(g, s.valueLabel, top.removeFromLeft(top.getWidth() * 0.42f), 22.0f, false,
                 juce::Justification::centredLeft, dim);
        glowText(g, s.valueText, top, 30.0f, true, juce::Justification::centredRight, amber);
        return;
    }
    juce::Path arrow;  // ▾: the display is a menu
    const auto ab = top.removeFromRight(20.0f).withSizeKeepingCentre(14.0f, 9.0f);
    arrow.addTriangle(ab.getX(), ab.getY(), ab.getRight(), ab.getY(), ab.getCentreX(), ab.getBottom());
    g.setColour(s.hover ? amber : dim);
    g.fillPath(arrow);
    glowText(g, juce::String::fromUTF8(s.model->name).toUpperCase(), top.withTrimmedRight(6.0f), 26.0f, false,
             juce::Justification::centredLeft, amber);
}

// Peak frequency on the right, the scale 100 Hz .. 5 kHz to its left: a thin lit line with decade
// ticks, the model's sweep as a brighter band, a glowing dot at the current peak.
void paintSweep(juce::Graphics& g, juce::Rectangle<float> mid, const DisplayState& s, juce::Colour amber,
                juce::Colour dim) {
    const auto& m = *s.model;
    const double peak = s.peakHz;
    const auto readout = mid.removeFromRight(104.0f);
    if (!s.wahOn) glowText(g, "BYPASS", readout, 22.0f, true, juce::Justification::centredRight, dim);
    else if (peak > 0.0) glowText(g, hzText(peak), readout, 26.0f, true, juce::Justification::centredRight, amber);
    const auto bar = mid.withTrimmedRight(14.0f);
    const double lo = std::log(100.0), hi = std::log(5000.0);
    auto xAt = [&](double hz) {
        return bar.getX() + bar.getWidth() * (float)juce::jlimit(0.0, 1.0, (std::log(hz) - lo) / (hi - lo));
    };
    const float axis = bar.getCentreY();
    g.setColour(amber.withAlpha(0.45f));
    g.fillRect(bar.getX(), axis - 0.75f, bar.getWidth(), 1.5f);
    for (const int hz : {100, 200, 500, 1000, 2000, 5000}) {  // decade marks, no labels
        const float h = (hz == 100 || hz == 5000) ? 18.0f : hz == 1000 ? 14.0f : 10.0f;
        g.fillRect(xAt((double)hz) - 0.75f, axis - h / 2.0f, 1.5f, h);
    }
    // Range moves the whole sweep
    const double heel = m.peakHzAt(m.pedalToPot(0.0)) * s.rangeShift, toe = m.peakHzAt(m.pedalToPot(1.0)) * s.rangeShift;
    if (heel > 0.0 && toe > 0.0) {
        const float x0 = xAt(std::min(heel, toe)), x1 = xAt(std::max(heel, toe));
        juce::Path band;
        band.addRoundedRectangle(x0, axis - 3.5f, juce::jmax(7.0f, x1 - x0), 7.0f, 3.5f);
        juce::DropShadow(amber.withAlpha(0.35f), 8, {}).drawForPath(g, band);
        g.setColour(amber.withAlpha(0.55f));
        g.fillPath(band);
    }
    if (peak > 0.0) {
        const float x = xAt(peak);
        const float a = s.wahOn ? 1.0f : 0.35f;
        g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f * a), x, axis, amber.withAlpha(0.0f), x + 16.0f,
                                               axis, true));
        g.fillEllipse(juce::Rectangle<float>(32.0f, 32.0f).withCentre({x, axis}));
        g.setColour(amber.brighter(0.4f).withAlpha(a));
        g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, axis}));
    }
}

// The model's extra knob: its name, a lit track with a dot to drag, its value.
void paintExtraKnob(juce::Graphics& g, juce::Rectangle<float> row, const DisplayState& s, juce::Colour amber,
                    juce::Colour dim) {
    glowText(g, juce::String::fromUTF8(s.model->knobName), row.removeFromLeft(124.0f), 21.0f, true,
             juce::Justification::centredLeft, s.extraKnobActive ? amber : dim);
    const float v = s.extraKnob;
    glowText(g, juce::String(juce::roundToInt(v * 100.0f)) + " %", row.removeFromRight(64.0f), 21.0f, false,
             juce::Justification::centredRight, amber);
    const auto track = row.reduced(8.0f, 0.0f);
    const float y = track.getCentreY(), x = track.getX() + track.getWidth() * v;
    g.setColour(amber.withAlpha(0.3f));
    g.fillRoundedRectangle(track.getX(), y - 1.5f, track.getWidth(), 3.0f, 1.5f);
    g.setColour(amber.withAlpha(0.7f));
    g.fillRoundedRectangle(track.getX(), y - 1.5f, x - track.getX(), 3.0f, 1.5f);
    g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f), x, y, amber.withAlpha(0.0f), x + 14.0f, y, true));
    g.fillEllipse(juce::Rectangle<float>(28.0f, 28.0f).withCentre({x, y}));
    g.setColour(amber.brighter(s.extraKnobActive ? 0.6f : 0.4f));
    g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, y}));
}
}  // namespace

DisplayRows displayRows(juce::Rectangle<float> glass, bool withExtra) {
    auto r = glass.reduced(16.0f, 10.0f);
    DisplayRows rows;
    if (withExtra) {  // tighter, to make room for the extra knob's row
        rows.top = r.removeFromTop(38.0f);
        r.removeFromTop(2.0f);
        rows.mid = r.removeFromTop(40.0f);
        r.removeFromTop(4.0f);
        rows.meters = r.removeFromTop(26.0f);
        r.removeFromTop(8.0f);
        rows.extra = r.removeFromTop(28.0f);
    } else {
        rows.top = r.removeFromTop(44.0f);
        r.removeFromTop(6.0f);
        rows.mid = r.removeFromTop(48.0f);
        r.removeFromTop(6.0f);
        rows.meters = r.removeFromTop(30.0f);
    }
    return rows;
}

void paintDisplay(juce::Graphics& g, juce::Rectangle<float> glass, const DisplayState& s) {
    const auto amber = kAmber.brighter(0.15f);
    const auto dim = amber.withAlpha(0.8f);
    paintGlass(g, glass, amber, s.hover);

    const bool withExtra = s.model->knobName != nullptr;
    const auto rows = displayRows(glass, withExtra);
    paintTopRow(g, rows.top, s, amber, dim);
    paintSweep(g, rows.mid, s, amber, dim);
    auto meters = rows.meters;
    paintMeter(g, meters.removeFromLeft(meters.getWidth() * 0.5f).withTrimmedRight(8.0f), "IN", s.meterInDb, amber,
               dim);
    paintMeter(g, meters.withTrimmedLeft(8.0f), "OUT", s.meterOutDb, amber, dim);
    if (withExtra) paintExtraKnob(g, rows.extra, s, amber, dim);

    paintReflection(g, glass);
}

}  // namespace ui
