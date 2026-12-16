#include "WahGutsPanel.h"

#include "PartText.h"
#include "Theme.h"

namespace ui {

namespace {
juce::String peakText(const wah::PeakInfo& p) {
    if (!p.stable) return "OSCILLATES";
    return hzText(p.hz) + "  Q " + juce::String(p.q, 1);
}
}  // namespace

WahGutsPanel::WahGutsPanel(WahLabProcessor& p)
    : GutsPanel("Travel moves at once. Part values rebuild the circuit when the slider stops (a short click). "
                "Readout: the wah's resonance at stock Q and Range, Original response. Copy, and paste the "
                "values back to have them put in the model.",
                "Resonance"),
      processor(p) {
    start();
}

void WahGutsPanel::rebuild() {
    const auto& m = processor.model();
    shownModel = &m;
    clearRows(juce::String::fromUTF8(m.name));
    addRow("Taper base", {}, logRange(1.0, 1e6), m.taperBase,
           "How the pot's resistance follows the pedal: 1 = linear, higher = more of the sweep near the heel "
           "(t = (base^r - 1) / (base - 1)).");
    addRow("Heel rotation", {}, {0.0, 1.0, 0.001}, m.heelRotation,
           "How far the pot is turned with the heel down, 0..1 of its rotation (pot position t = 1: the heel end).");
    addRow("Toe rotation", {}, {0.0, 1.0, 0.001}, m.toeRotation, "How far the pot is turned with the toe down, 0..1.");
    for (int i = 0; i < m.numParts(); ++i) addPartRow(m.parts[(size_t)i]);
    fitRows();
    processor.guts().measure();
}

double WahGutsPanel::value(int row) const {
    const auto& t = processor.guts().tuned();
    if (row == kTaper) return t.taperBase;
    if (row == kHeel) return t.heelRotation;
    if (row == kToe) return t.toeRotation;
    return processor.tweaks().value(row - kFirstPart);
}

WahGuts::Travel WahGutsPanel::travelOf(int row) {
    return row == kTaper ? WahGuts::Travel::taper : row == kHeel ? WahGuts::Travel::heel : WahGuts::Travel::toe;
}

bool WahGutsPanel::changed(int row) const {
    if (row < kFirstPart) return processor.guts().changed(travelOf(row));
    return processor.tweaks().changed(row - kFirstPart);
}

void WahGutsPanel::setValue(int row, double value) {
    if (row < kFirstPart) processor.guts().setTravel(travelOf(row), value);
    else processor.tweaks().setValue(row - kFirstPart, value);
}

juce::String WahGutsPanel::readout() const {
    const auto ro = processor.guts().readout();
    if (ro.noOperatingPoint) return "no DC operating point with these values";
    if (!ro.valid) return "measuring...";
    juce::String text = "Heel " + peakText(ro.heel) + "    Mid " + peakText(ro.mid) + "    Toe " + peakText(ro.toe);
    if (ro.measuring) text << "   ...";
    return text;
}

}  // namespace ui
