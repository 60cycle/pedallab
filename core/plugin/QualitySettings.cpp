#include "QualitySettings.h"

#include "Theme.h"

namespace ui {

QualitySettings::QualitySettings(juce::AudioProcessorValueTreeState& apvts, const juce::String& qualityId,
                                 CpuMeter& meter, const juce::String& gutsTip)
    : cpu(meter) {
    qualityLabel.setText("Quality", juce::dontSendNotification);
    qualityLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    qualityLabel.setColour(juce::Label::textColourId, kText);
    cpuLabel.setJustificationType(juce::Justification::centredRight);
    cpuLabel.setTooltip("How much of the time the audio allows this instance takes to run (on one core). "
                        "Quality is what changes it most.");
    cpuLabel.setFont(juce::FontOptions(12.5f));
    cpuLabel.setColour(juce::Label::textColourId, kDim);
    cpuLabel.setMinimumHorizontalScale(0.75f);
    cpu.hold(true);  // timed only while the panel is open

    quality.addItemList(apvts.getParameter(qualityId)->getAllValueStrings(), 1);
    quality.setColour(juce::ComboBox::backgroundColourId, kInk);
    quality.setColour(juce::ComboBox::textColourId, kText);
    quality.setColour(juce::ComboBox::arrowColourId, kAmber);
    const juce::String qualityTip = "How fast the circuit runs inside the plugin. High is the most faithful, with the "
                                    "least harshness when driven hard. Normal uses less CPU: pick it for many "
                                    "instances or a busy machine.";
    quality.setTooltip(qualityTip);
    qualityLabel.setTooltip(qualityTip);
    qualityAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, qualityId, quality);

    styleButton(gutsButton);
    gutsButton.setTooltip(gutsTip);
    gutsButton.onClick = [this] {
        // The callout is modal: left open, it blocks the Guts window's close button (JUCE ignores
        // a window manager close for a window blocked by a modal component). dismiss() is async.
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        if (onGuts) onGuts();
    };
    for (auto* c : std::initializer_list<juce::Component*>{&qualityLabel, &cpuLabel, &quality, &gutsButton})
        addAndMakeVisible(c);
    startTimer(330);  // a few times a second: readable, not flickering
    timerCallback();
}

QualitySettings::~QualitySettings() { cpu.hold(false); }

void QualitySettings::resized() {
    auto r = getLocalBounds();
    auto labels = r.removeFromTop(22);
    cpuLabel.setBounds(labels.removeFromRight(110));
    qualityLabel.setBounds(labels);
    quality.setBounds(r.removeFromTop(26));
    r.removeFromTop(14);
    gutsButton.setBounds(r.removeFromTop(26).removeFromLeft(120));
}

void SettingsCallout::paint(juce::Graphics& g) { g.fillAll(kPanel); }

void QualitySettings::timerCallback() {
    cpuLabel.setText("CPU " + juce::String(cpu.load() * 100.0, 1) + " %", juce::dontSendNotification);
}

}  // namespace ui
