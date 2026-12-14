#include "PartsPanel.h"

#include "PartText.h"

namespace ui {

PartsPanel::PartsPanel(PartTweaks& t, const juce::String& h, const juce::String& hintText,
                       std::function<juce::String()> readout, std::function<juce::String()> more)
    : GutsPanel(hintText, 200, 74), tweaks(t), heading(h), readoutText(std::move(readout)), extra(std::move(more)) {
    start();
}

void PartsPanel::rebuild() {
    shownModel = tweaks.modelId();
    clearRows("Guts: " + juce::String::fromUTF8(tweaks.modelName()) + "  (" + tweaks.modelId() + ")");
    for (int i = 0; i < tweaks.numParts(); ++i) {
        const auto& spec = tweaks.spec(i);
        const juce::String unit = juce::String(spec.unit).isEmpty() ? juce::String() : " (" + juce::String(spec.unit) + ")";
        addRow(juce::String(spec.name) + unit, logRange(spec.min, spec.max), spec.value,
               juce::String(spec.name) + ": " + partText(spec.min) + " .. " + partText(spec.max) + " " + spec.unit +
                   ", the model's value " + partText(spec.value) + ".");
    }
    fitRows();
}

}  // namespace ui
