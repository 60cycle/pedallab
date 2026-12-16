#include "Overlays.h"

#include <algorithm>
#include <cmath>

#include "Theme.h"

namespace ui {

// Peak frequency on the right, the scale 100 Hz .. 5 kHz to its left: a thin lit line with decade
// ticks, the model's sweep as a brighter band, a glowing dot at the current peak.
void paintPeakRow(juce::Graphics& g, juce::Rectangle<float> mid, const wah::WahModel& m, double peakHz,
                  double rangeShift, bool on, juce::Colour amber, juce::Colour dim) {
    const double peak = peakHz;
    const auto readout = mid.removeFromRight(104.0f);
    if (!on) glowText(g, "BYPASS", readout, 22.0f, true, juce::Justification::centredRight, dim);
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
    const double heel = m.peakHzAt(m.pedalToPot(0.0)) * rangeShift, toe = m.peakHzAt(m.pedalToPot(1.0)) * rangeShift;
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
        const float a = on ? 1.0f : 0.35f;
        g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f * a), x, axis, amber.withAlpha(0.0f), x + 16.0f,
                                               axis, true));
        g.fillEllipse(juce::Rectangle<float>(32.0f, 32.0f).withCentre({x, axis}));
        g.setColour(amber.brighter(0.4f).withAlpha(a));
        g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, axis}));
    }
}

WahDisplayRows wahDisplayRows(juce::Rectangle<float> glass, bool withExtra) {
    auto r = glass.reduced(16.0f, 10.0f);
    WahDisplayRows rows;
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

}  // namespace ui
