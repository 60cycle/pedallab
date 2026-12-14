#include "SettingsPanel.h"

#include "Theme.h"

namespace ui {

SettingsPanel::SettingsPanel(WahLabProcessor& p) : processor(p) {
    title.setText("Expression pedal", juce::dontSendNotification);
    title.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kText);
    qualityLabel.setText("Quality", juce::dontSendNotification);
    qualityLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    qualityLabel.setColour(juce::Label::textColourId, kText);
    cpuLabel.setJustificationType(juce::Justification::centredRight);
    cpuLabel.setTooltip("How much of the time the audio allows this instance takes to run (on one core). "
                        "Quality is what changes it most.");
    processor.holdCpuMeter(true);  // timed only while this panel is open
    for (auto* l : {&rangeStatus, &midiStatus, &cpuLabel}) {
        l->setFont(juce::FontOptions(12.5f));
        l->setColour(juce::Label::textColourId, kDim);
        l->setMinimumHorizontalScale(0.75f);
    }
    for (auto* c : std::initializer_list<juce::Component*>{&title, &qualityLabel, &rangeStatus, &midiStatus,
                                                           &learnButton, &invertButton, &resetButton, &quality,
                                                           &devButton, &cpuLabel})
        addAndMakeVisible(c);
    for (auto* b : {&learnButton, &invertButton, &resetButton, &devButton}) styleButton(*b);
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
    devButton.setTooltip("For dialing a model in by ear: its pedal travel and part values, in a window of its own.");
    devButton.onClick = [this] {
        // The callout is modal: left open, it blocks the dev window's close button (JUCE ignores
        // a window manager close for a window blocked by a modal component). dismiss() is async.
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        if (onDev) onDev();
    };

    quality.addItemList(processor.apvts.getParameter(params::id::quality)->getAllValueStrings(), 1);
    quality.setColour(juce::ComboBox::backgroundColourId, kInk);
    quality.setColour(juce::ComboBox::textColourId, kText);
    quality.setColour(juce::ComboBox::arrowColourId, kAmber);
    const juce::String qualityTip = "How fast the circuit runs inside the plugin. High is the most faithful, with the "
                                    "least harshness when driven hard. Normal uses less CPU: pick it for many "
                                    "instances or a busy machine.";
    quality.setTooltip(qualityTip);
    qualityLabel.setTooltip(qualityTip);
    qualityAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts,
                                                                                         params::id::quality, quality);
    setSize(300, 236);
    startTimerHz(15);
    timerCallback();
}

SettingsPanel::~SettingsPanel() { processor.holdCpuMeter(false); }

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
    auto qualityRow = r.removeFromTop(22);
    cpuLabel.setBounds(qualityRow.removeFromRight(110));
    qualityLabel.setBounds(qualityRow);
    quality.setBounds(r.removeFromTop(26));
    r.removeFromTop(14);
    devButton.setBounds(r.removeFromTop(26).removeFromLeft(120));
}

void SettingsPanel::timerCallback() {
    if (cpuTicks-- <= 0) {  // a few times a second: readable, not flickering
        cpuTicks = 4;
        cpuLabel.setText("CPU " + juce::String(processor.cpuLoad() * 100.0, 1) + " %", juce::dontSendNotification);
    }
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
