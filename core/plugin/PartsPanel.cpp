#include "PartsPanel.h"

#include "PartText.h"

namespace ui {

PartsPanel::PartsPanel(PartTweaks& t, const juce::String& h, const juce::String& hintText, const juce::String& name,
                       std::function<juce::String()> readout)
    : GutsPanel(hintText, name), tweaks(t), heading(h), readoutName(name), readoutText(std::move(readout)) {
    start();
}

void PartsPanel::rebuild() {
    shownModel = tweaks.modelId();
    clearRows(juce::String::fromUTF8(tweaks.modelName()), tweaks.modelId());
    for (int i = 0; i < tweaks.numParts(); ++i) {
        const auto& spec = tweaks.spec(i);
        addRow(spec.name, spec.unit, logRange(spec.min, spec.max), spec.value,
               juce::String(spec.name) + ": " + partText(spec.min) + " .. " + partText(spec.max) + " " + spec.unit +
                   ", the model's value " + partText(spec.value) + ".");
    }
    fitRows();
}

}  // namespace ui
