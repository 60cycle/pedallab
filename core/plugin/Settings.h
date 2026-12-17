// The gear's callout, the same in every lab: the lab's own setup on top if it has any (WahLab's
// expression pedal), Quality with the CPU load next to it, then rows that open more (matching
// DRIVE to the guitar, the Guts window, About), then notices on glass: a newer PedalLab when one is out (UpdateCheck.h), and
// support on Ko-fi.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

#include "CpuMeter.h"
#include "UpdateCheck.h"

namespace ui {

// A row that opens more: an icon, a title (over a dim line, if any), a chevron.
class SettingsRow : public juce::Button {
public:
    SettingsRow(juce::Path icon, const juce::String& title, const juce::String& line = {});
    static constexpr int kHeight = 40;  // without a line
    int heightFor(int width) const;      // with its line, wrapped to `width`

private:
    void paintButton(juce::Graphics& g, bool over, bool down) override;
    juce::Rectangle<float> textArea(juce::Rectangle<float> r) const;  // between the icon and the chevron
    juce::Path icon;
    juce::String line;
};

// A notice on glass: an optional icon, a title (over a dim line, if any), an amber button opening
// a page.
class Notice : public juce::Component {
public:
    Notice(juce::Path icon, const juce::String& action, const juce::String& url);
    void setText(const juce::String& title, const juce::String& line, bool lit);
    void paint(juce::Graphics& g) override;
    void resized() override;
    int height() const { return line.isEmpty() ? 44 : 54; }

private:
    juce::Path icon;
    juce::String title, line;
    bool lit = false;
    juce::TextButton button;
};

class SettingsCallout : public juce::Component, private juce::Timer {
public:
    // `quality`: the Quality parameter's ID; `gutsTip`: what the lab's Guts panel is for; `top`:
    // the lab's own setup, at its height, or null.
    SettingsCallout(juce::AudioProcessorValueTreeState& apvts, const juce::String& quality, CpuMeter& cpu,
                    const juce::String& labName, const juce::String& gutsTip, std::unique_ptr<juce::Component> top);
    ~SettingsCallout() override;
    std::function<void()> onMatch, onGuts, onAbout;  // after the callout closed

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    static constexpr int kWidth = 300, kPad = 16;
    void timerCallback() override;
    void showUpdates();  // the update notice, if updates has found a newer release
    int heightNeeded() const;
    void close();

    CpuMeter& cpu;
    juce::SharedResourcePointer<UpdateCheck> updates;
    UpdateCheck::State shownState{};
    std::unique_ptr<juce::Component> top;
    juce::Label qualityLabel, cpuLabel;
    juce::ComboBox quality;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> qualityAtt;
    SettingsRow match, guts, about;
    Notice update, support;
    int ruleY = 0, topRuleY = 0;
};

}  // namespace ui
