#include "SettingsPanel.h"

#include "Theme.h"

namespace ui {

SettingsPanel::SettingsPanel(WahLabProcessor& p)
    : processor(p),
      qualitySettings(p.apvts, params::id::quality, p.cpuMeter(),
                      "For dialing a model in by ear: its pedal travel and part values, in a window of its own.") {
    title.setText("Expression pedal", juce::dontSendNotification);
    title.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    for (auto* l : {&rangeStatus, &midiStatus}) {
        l->setFont(juce::FontOptions(12.5f));
        l->setColour(juce::Label::textColourId, kDim);
        l->setMinimumHorizontalScale(0.75f);
    }
    for (auto* c : std::initializer_list<juce::Component*>{&title, &rangeStatus, &midiStatus, &learnButton,
                                                           &invertButton, &resetButton, &qualitySettings})
        addAndMakeVisible(c);
    for (auto* b : {&learnButton, &invertButton, &resetButton}) styleButton(*b);
    learnButton.setTooltip("Usually not needed: any expression pedal is picked up and calibrated automatically. "
                           "Learn fixes it exactly: click, rock the pedal fully heel to toe a couple of times, "
                           "click Done.");
    invertButton.setTooltip("Swap heel and toe, for pedals that send the reverse direction.");
    resetButton.setTooltip("Back to automatic: any expression pedal, range calibrated as you play.");
    invertButton.setClickingTogglesState(true);
    invertAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts,
                                                                                      params::id::invert, invertButton);
    learnButton.onClick = [this] {
        auto& pedal = processor.pedal();
        if (pedal.isLearning()) {
            if (!pedal.finishLearn()) learnFailedTicks = 45;  // ~3 s message
        } else {
            pedal.startLearn();
            learnFailedTicks = 0;
        }
    };
    resetButton.onClick = [this] { processor.pedal().reset(); };
    qualitySettings.onGuts = [this] {
        if (onGuts) onGuts();
    };
    setSize(300, 236);
    startTimerHz(15);
    timerCallback();
}

void SettingsPanel::paint(juce::Graphics& g) { g.fillAll(kPanel); }

void SettingsPanel::resized() {
    auto r = getLocalBounds().reduced(14, 10);
    title.setBounds(r.removeFromTop(22));
    auto row = r.removeFromTop(26);
    const int w = row.getWidth() / 3;
    learnButton.setBounds(row.removeFromLeft(w).withTrimmedRight(3));
    invertButton.setBounds(row.removeFromLeft(w).reduced(3, 0));
    resetButton.setBounds(row.withTrimmedLeft(3));
    r.removeFromTop(4);
    rangeStatus.setBounds(r.removeFromTop(20));
    midiStatus.setBounds(r.removeFromTop(20));
    r.removeFromTop(10);
    qualitySettings.setBounds(r.removeFromTop(QualitySettings::kHeight));
}

void SettingsPanel::timerCallback() {
    const auto& pedal = processor.pedal();
    const bool learning = pedal.isLearning();
    learnButton.setButtonText(learning ? "Done" : "Learn");
    learnButton.setToggleState(learning, juce::dontSendNotification);
    invertButton.setEnabled(!learning);
    resetButton.setEnabled(!learning);
    auto status = pedal.status();
    if (!learning && learnFailedTicks > 0) {
        --learnFailedTicks;
        status.range = "Pedal barely moved: nothing changed";
    }
    rangeStatus.setText(status.range, juce::dontSendNotification);
    midiStatus.setText(status.midi, juce::dontSendNotification);
}

}  // namespace ui
