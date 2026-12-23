// A Guts panel (GutsPanel) for a lab whose models offer part values (PartTweaks): a row per part
// of the current model, and a readout the lab gives, such as the DC bias the values give. Copy
// puts the values on the clipboard, and the readout after them.
#pragma once

#include <functional>

#include "GutsPanel.h"
#include "PartTweaks.h"

namespace ui {

class PartsPanel : public GutsPanel {
public:
    // `readout`: what the values give, a line; `readoutName`: what that is ("Bias").
    PartsPanel(PartTweaks& tweaks, const juce::String& heading, const juce::String& hint,
               const juce::String& readoutName, std::function<juce::String()> readout);

private:
    bool modelChanged() const override { return tweaks.modelId() != shownModel; }
    void rebuild() override;
    double value(int row) const override { return tweaks.value(row); }
    bool changed(int row) const override { return tweaks.changed(row); }
    void setValue(int row, double value) override { tweaks.setValue(row, value); }
    void resetAll() override { tweaks.resetAll(); }
    juce::String readout() const override { return readoutText(); }
    juce::String summary() const override {
        return tweaks.summary(heading) + "  " + readoutName + ": " + readoutText() + "\n";
    }

    PartTweaks& tweaks;
    const juce::String heading, readoutName;
    std::function<juce::String()> readoutText;
    const char* shownModel = nullptr;
};

}  // namespace ui
