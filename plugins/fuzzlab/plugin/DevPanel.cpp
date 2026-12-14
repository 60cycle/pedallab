#include "DevPanel.h"

#include <cmath>

#include "PartText.h"

namespace ui {

DevPanel::DevPanel(FuzzLabProcessor& p)
    : GutsPanel("Part values rebuild the circuit when the slider stops (a short click). Leakage is Icbo, the "
                "collector-base leakage with the emitter open; a base-open tester reads about (gain + 1) times "
                "that. Bias: the DC voltages at the operating point. Copy, and paste the values back to have "
                "them put in the model.",
                200, 74),
      processor(p) {
    start();
}

void DevPanel::rebuild() {
    const auto& m = processor.model();
    shownModel = &m;
    clearRows("Guts: " + juce::String::fromUTF8(m.name) + "  (" + m.id + ")");
    for (int i = 0; i < m.numParts(); ++i) {
        const auto& spec = m.parts[(size_t)i];
        const juce::String unit = juce::String(spec.unit).isEmpty() ? juce::String() : " (" + juce::String(spec.unit) + ")";
        addRow(juce::String(spec.name) + unit, logRange(spec.min, spec.max), spec.value,
               juce::String(spec.name) + ": " + partText(spec.min) + " .. " + partText(spec.max) + " " + spec.unit +
                   ", the model's value " + partText(spec.value) + ".");
    }
    fitRows();
}

bool DevPanel::changed(int row) const { return !std::isnan(processor.dev().tweaks().parts[(size_t)row]); }

void DevPanel::setValue(int row, double value) {
    auto t = processor.dev().tweaks();
    t.parts[(size_t)row] = value;
    processor.dev().setTweaks(t);
}

juce::String DevPanel::readout() const {
    juce::String text = "Bias:";
    if (!processor.dev().biasValid()) return text + "   no DC operating point with these values";
    for (const auto& b : processor.dev().bias())
        if (b.name != nullptr) text << "   " << b.name << " " << juce::String(b.volts, 2) << " V";
    return text;
}

}  // namespace ui
