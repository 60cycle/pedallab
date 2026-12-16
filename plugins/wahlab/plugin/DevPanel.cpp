#include "DevPanel.h"

#include "PartText.h"
#include "Theme.h"

namespace ui {

namespace {
juce::String peakText(const wah::PeakInfo& p) {
    if (!p.stable) return "OSCILLATES";
    return hzText(p.hz) + "  Q " + juce::String(p.q, 1);
}
}  // namespace

DevPanel::DevPanel(WahLabProcessor& p)
    : GutsPanel("Travel moves at once. Part values rebuild the circuit when the slider stops (a short click). "
                "Readout: the wah's resonance at stock Q and Range, Original response. Copy, and paste the "
                "values back to have them put in the model.",
                "Resonance"),
      processor(p) {
    start();
}

void DevPanel::rebuild() {
    const auto& m = processor.model();
    shownModel = &m;
    clearRows(juce::String::fromUTF8(m.name));
    addRow("Taper base", {}, logRange(1.0, 1e6), m.taperBase,
           "How the pot's resistance follows the pedal: 1 = linear, higher = more of the sweep near the heel "
           "(t = (base^r - 1) / (base - 1)).");
    addRow("Heel rotation", {}, {0.0, 1.0, 0.001}, m.heelRotation,
           "How far the pot is turned with the heel down, 0..1 of its rotation (pot position t = 1: the heel end).");
    addRow("Toe rotation", {}, {0.0, 1.0, 0.001}, m.toeRotation, "How far the pot is turned with the toe down, 0..1.");
    for (int i = 0; i < m.numParts(); ++i) {
        const auto& spec = m.parts[(size_t)i];
        addRow(spec.name, spec.unit, logRange(spec.min, spec.max), spec.value,
               juce::String(spec.name) + ": " + partText(spec.min) + " .. " + partText(spec.max) + " " + spec.unit +
                   ", the model's value " + partText(spec.value) + ".");
    }
    fitRows();
    processor.dev().measure();
}

double DevPanel::value(int row) const {
    const auto& t = processor.dev().tuned();
    if (row == kTaper) return t.taperBase;
    if (row == kHeel) return t.heelRotation;
    if (row == kToe) return t.toeRotation;
    return processor.tweaks().value(row - kFirstPart);
}

DevTuning::Travel DevPanel::travelOf(int row) {
    return row == kTaper ? DevTuning::Travel::taper : row == kHeel ? DevTuning::Travel::heel : DevTuning::Travel::toe;
}

bool DevPanel::changed(int row) const {
    if (row < kFirstPart) return processor.dev().changed(travelOf(row));
    return processor.tweaks().changed(row - kFirstPart);
}

void DevPanel::setValue(int row, double value) {
    if (row < kFirstPart) processor.dev().setTravel(travelOf(row), value);
    else processor.tweaks().setValue(row - kFirstPart, value);
}

juce::String DevPanel::readout() const {
    const auto ro = processor.dev().readout();
    if (ro.noOperatingPoint) return "no DC operating point with these values";
    if (!ro.valid) return "measuring...";
    juce::String text = "Heel " + peakText(ro.heel) + "    Mid " + peakText(ro.mid) + "    Toe " + peakText(ro.toe);
    if (ro.measuring) text << "   ...";
    return text;
}

}  // namespace ui
