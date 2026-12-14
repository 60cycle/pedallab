#pragma once

#include "GutsPanel.h"
#include "PluginProcessor.h"

namespace ui {

// WahLab's Guts panel (GutsPanel; DevTuning does the work): the current model's pedal travel and
// part values, and what they give: the resonant peak and Q at heel, mid and toe, measured in the
// background.
class DevPanel : public GutsPanel {
public:
    explicit DevPanel(WahLabProcessor& p);

private:
    // rows: taper, heel, toe, then the model's parts
    enum { kTaper, kHeel, kToe, kFirstPart };
    static double& tweakOf(DevTweaks& t, int row);  // the tweak a row changes

    bool modelChanged() const override { return &processor.model() != shownModel; }
    void rebuild() override;
    double value(int row) const override;
    bool changed(int row) const override;
    void setValue(int row, double value) override;
    void resetAll() override { processor.dev().setTweaks({}); }
    juce::String readout() const override;
    juce::String summary() const override { return processor.dev().summary(); }

    WahLabProcessor& processor;
    const wah::WahModel* shownModel = nullptr;
};

}  // namespace ui
