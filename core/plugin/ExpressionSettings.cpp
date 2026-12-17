#include "ExpressionSettings.h"

#include "Theme.h"

namespace ui {

ExpressionSettings::ExpressionSettings(PedalSetup& p, juce::AudioProcessorValueTreeState& apvts,
                                       const juce::String& name)
    : pedal(p), glass(p, apvts) {
    title.setText(name, juce::dontSendNotification);
    title.setFont(font(14.0f, true));
    title.setBorderSize({});
    for (auto* c : std::initializer_list<juce::Component*>{&title, &connectedButton, &glass, &learnButton, &resetButton})
        addAndMakeVisible(c);
    connectedButton.setTooltip("Untick and this plugin ignores MIDI and the Expression parameter, so a pedal "
                               "meant for another track moves nothing here. The controls on screen still work.");
    learnButton.setTooltip("Usually not needed: any expression pedal is picked up and calibrated automatically. "
                           "Learn fixes it exactly: click, rock the pedal fully heel to toe a couple of times, "
                           "click Done.");
    resetButton.setTooltip("Back to automatic: any expression pedal, range calibrated as you play.");
    connectedAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, params::id::pedalConnected, connectedButton);
    connectedButton.onClick = [this] { pedal.markAnswered(); };  // the first-open question too
    learnButton.onClick = [this] {
        if (!pedal.isLearning()) pedal.startLearn();
        else if (!pedal.finishLearn()) glass.note("BARELY MOVED: NOTHING CHANGED");
    };
    resetButton.onClick = [this] { pedal.reset(); };
    setSize(268, 22 + 8 + PedalGlass::kHeight + 8 + 30);  // the callout sets the width
    startTimerHz(15);
    timerCallback();
}

void ExpressionSettings::resized() {
    auto r = getLocalBounds();
    auto top = r.removeFromTop(22);
    connectedButton.setBounds(top.removeFromRight(100));
    title.setBounds(top);
    r.removeFromTop(8);
    glass.setBounds(r.removeFromTop(PedalGlass::kHeight));
    r.removeFromTop(8);
    const auto row = r.removeFromTop(30);
    learnButton.setBounds(row.withWidth(row.getWidth() / 2 - 4));
    resetButton.setBounds(row.withTrimmedLeft(row.getWidth() / 2 + 4));
}

void ExpressionSettings::timerCallback() {
    const bool learning = pedal.isLearning(), connected = pedal.isConnected();
    learnButton.setButtonText(learning ? "Done" : "Learn");
    learnButton.setToggleState(learning, juce::dontSendNotification);  // amber while it runs
    connectedButton.setEnabled(!learning);
    learnButton.setEnabled(connected);
    resetButton.setEnabled(connected && !learning);
}

}  // namespace ui
