#include "ExpressionSettings.h"

#include "Theme.h"

namespace ui {

ExpressionSettings::ExpressionSettings(PedalSetup& p, juce::AudioProcessorValueTreeState& apvts,
                                       const juce::String& name)
    : pedal(p), title(name), glass(p, apvts) {
    for (auto* c : std::initializer_list<juce::Component*>{&connectedButton, &glass, &learnButton, &resetButton})
        addAndMakeVisible(c);
    connectedButton.setTooltip("Off: this plugin ignores MIDI and the Expression parameter, so a pedal "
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
    // the caption, then the card: Connected, the glass (8 round it but at its top), the buttons
    setSize(268, kCaptionHeight + kCaptionGap + kSwitchRow + PedalGlass::kHeight + 8 + 1 + kButtonRow);
    startTimerHz(15);
    timerCallback();
}

juce::Rectangle<int> ExpressionSettings::card() const {
    return getLocalBounds().withTrimmedTop(kCaptionHeight + kCaptionGap);
}

void ExpressionSettings::paint(juce::Graphics& g) {
    paintCaption(g, getLocalBounds().removeFromTop(kCaptionHeight), title);
    const auto c = card();
    paintCard(g, c);
    paintCardRule(g, c.withTop(learnButton.getY() - 1).withHeight(1));
    paintCardRule(g, juce::Rectangle<int>(learnButton.getRight(), learnButton.getY(), 1, kButtonRow));
}

void ExpressionSettings::resized() {
    auto r = card();
    connectedButton.setBounds(r.removeFromTop(kSwitchRow));
    glass.setBounds(r.removeFromTop(PedalGlass::kHeight).reduced(8, 0));
    r.removeFromTop(8 + 1);
    const auto row = r.removeFromTop(kButtonRow);
    learnButton.setBounds(row.withWidth(row.getWidth() / 2));
    resetButton.setBounds(row.withTrimmedLeft(row.getWidth() / 2 + 1));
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
