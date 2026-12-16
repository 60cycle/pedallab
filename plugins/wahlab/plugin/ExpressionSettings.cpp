#include "ExpressionSettings.h"

#include "Theme.h"

namespace ui {

ExpressionSettings::ExpressionSettings(WahLabProcessor& p) : processor(p) {
    title.setText("Expression pedal", juce::dontSendNotification);
    title.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    for (auto* l : {&rangeStatus, &midiStatus}) {
        l->setFont(juce::FontOptions(12.5f));
        l->setColour(juce::Label::textColourId, kDim);
        l->setMinimumHorizontalScale(0.75f);
    }
    for (auto* c : std::initializer_list<juce::Component*>{&title, &rangeStatus, &midiStatus, &learnButton,
                                                           &invertButton, &resetButton})
        addAndMakeVisible(c);
    learnButton.setTooltip("Usually not needed: any expression pedal is picked up and calibrated automatically. "
                           "Learn fixes it exactly: click, rock the pedal fully heel to toe a couple of times, "
                           "click Done.");
    invertButton.setTooltip("Swap heel and toe, for pedals that send the reverse direction.");
    resetButton.setTooltip("Back to automatic: any expression pedal, range calibrated as you play.");
    invertButton.setClickingTogglesState(true);
    invertAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts,
                                                                                      params::id::invert, invertButton);
    invertButton.onClick = [this] { processor.pedal().remember(); };  // after the attachment set it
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
    setSize(268, 92);  // the callout sets the width
    startTimerHz(15);
    timerCallback();
}

void ExpressionSettings::resized() {
    auto r = getLocalBounds();
    title.setBounds(r.removeFromTop(22));
    auto row = r.removeFromTop(26);
    const int w = row.getWidth() / 3;
    learnButton.setBounds(row.removeFromLeft(w).withTrimmedRight(3));
    invertButton.setBounds(row.removeFromLeft(w).reduced(3, 0));
    resetButton.setBounds(row.withTrimmedLeft(3));
    r.removeFromTop(4);
    rangeStatus.setBounds(r.removeFromTop(20));
    midiStatus.setBounds(r.removeFromTop(20));
}

void ExpressionSettings::timerCallback() {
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
