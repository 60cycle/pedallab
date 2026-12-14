#pragma once

#include "GutsPanel.h"
#include "PluginProcessor.h"

namespace ui {

// FuzzLab's Guts panel (GutsPanel; DevTuning does the work): the current model's part values, and
// the DC bias they give, what a builder measures to set a pedal up.
class DevPanel : public GutsPanel {
public:
    explicit DevPanel(FuzzLabProcessor& p);

private:
    bool modelChanged() const override { return &processor.model() != shownModel; }
    void rebuild() override;
    double value(int row) const override { return processor.dev().parts()[(size_t)row]; }
    bool changed(int row) const override;
    void setValue(int row, double value) override;
    void resetAll() override { processor.dev().setTweaks({}); }
    juce::String readout() const override;
    juce::String summary() const override { return processor.dev().summary(); }

    FuzzLabProcessor& processor;
    const fuzz::FuzzModel* shownModel = nullptr;
};

}  // namespace ui
