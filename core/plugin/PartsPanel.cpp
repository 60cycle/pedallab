#include "PartsPanel.h"

namespace ui {

PartsPanel::PartsPanel(PartTweaks& t, const juce::String& h, const juce::String& hintLine, const juce::String& name,
                       std::function<juce::String()> readout)
    : GutsPanel(hintLine, name), tweaks(t), heading(h), readoutName(name), readoutText(std::move(readout)) {
    start();
}

void PartsPanel::rebuild() {
    shownModel = tweaks.modelId();
    clearRows(juce::String::fromUTF8(tweaks.modelName()));
    for (int i = 0; i < tweaks.numParts(); ++i) addPartRow(tweaks.spec(i));
    fitRows();
}

}  // namespace ui
