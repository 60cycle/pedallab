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
    // rows: the travel (taper, heel, toe), then the model's parts
    enum { kTaper, kHeel, kToe, kFirstPart };
    static DevTuning::Travel travelOf(int row);  // a row before kFirstPart

    bool modelChanged() const override { return &processor.model() != shownModel; }
    void rebuild() override;
    double value(int row) const override;
    bool changed(int row) const override;
    void setValue(int row, double value) override;
    void resetAll() override {
        processor.dev().resetTravel();
        processor.tweaks().resetAll();
    }
    juce::String readout() const override;
    juce::String summary() const override { return processor.dev().summary(); }

    WahLabProcessor& processor;
    const wah::WahModel* shownModel = nullptr;
};

}  // namespace ui
