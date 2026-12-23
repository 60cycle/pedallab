#pragma once

#include "GutsPanel.h"
#include "PluginProcessor.h"

namespace ui {

// WahLab's Guts panel (GutsPanel; WahGuts does the work): the current model's pedal travel and
// part values, and what they give: the resonant peak and Q at heel, mid and toe, measured in the
// background.
class WahGutsPanel : public GutsPanel {
public:
    explicit WahGutsPanel(WahLabProcessor& p);

private:
    // rows: the travel (taper, heel, toe), then the model's parts
    enum { kTaper, kHeel, kToe, kFirstPart };
    static WahGuts::Travel travelOf(int row);  // a row before kFirstPart

    bool modelChanged() const override { return &processor.model() != shownModel; }
    void rebuild() override;
    double value(int row) const override;
    bool changed(int row) const override;
    void setValue(int row, double value) override;
    void resetAll() override {
        processor.guts().resetTravel();
        processor.tweaks().resetAll();
    }
    juce::String readout() const override;
    juce::String summary() const override { return processor.guts().summary(); }

    WahLabProcessor& processor;
    const wah::WahModel* shownModel = nullptr;
};

}  // namespace ui
