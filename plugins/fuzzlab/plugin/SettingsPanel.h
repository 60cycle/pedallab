// The gear's callout: Quality and the CPU load, and the Guts button (QualitySettings, as in
// WahLab's, which also has its expression pedal there).
#pragma once

#include "PluginProcessor.h"
#include "QualitySettings.h"
#include "Theme.h"

namespace ui {

class SettingsPanel : public juce::Component {
public:
    explicit SettingsPanel(FuzzLabProcessor& p)
        : settings(p.apvts, params::id::quality, p.cpuMeter(),
                   "For dialing a model in by ear: its part values and the bias they give, in a window of its own.") {
        addAndMakeVisible(settings);
        setSize(300, QualitySettings::kHeight + 20);
    }
    QualitySettings settings;  // settings.onGuts: the Guts button
    void paint(juce::Graphics& g) override { g.fillAll(kPanel); }
    void resized() override { settings.setBounds(getLocalBounds().reduced(14, 10)); }
};

}  // namespace ui
