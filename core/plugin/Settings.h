// The gear's callout, the same in every lab, as grouped lists: a dim caption over each ink card.
// The lab's own setup on top if it has any (the expression pedal: ExpressionSettings.h), then
// Sound (Quality, with the CPU load beside its caption, and matching DRIVE to the guitar), then the
// lab (the Guts window, About), then a notice on glass: a newer PedalLab when one is out
// (UpdateCheck.h), else support on Ko-fi.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

#include "CpuMeter.h"
#include "UpdateCheck.h"

namespace ui {

// ---- the pieces of a card, shared with the lab's own setup

inline constexpr float kCardRadius = 6.0f;
inline constexpr int kCaptionHeight = 16, kCaptionGap = 6;  // a caption, and its gap to its card

// A card: ink, rounded, holding rows; a rule between two of them.
void paintCard(juce::Graphics& g, juce::Rectangle<int> card);
void paintCardRule(juce::Graphics& g, juce::Rectangle<int> rule);
// The dim caption over a card, `area` the caption's row.
void paintCaption(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text);

// A setting that is on or off, as a whole row of a card: its name on the left, a switch on the
// right, amber while on.
class Switch : public juce::Button {
public:
    explicit Switch(const juce::String& name);

private:
    void paintButton(juce::Graphics& g, bool over, bool down) override;
};

// A button along a card's bottom edge (Learn, Reset): text, a hover fill rounded where the card is;
// amber while on (Learn running).
class CardButton : public juce::Button {
public:
    CardButton(const juce::String& name, bool roundLeft, bool roundRight);

private:
    void paintButton(juce::Graphics& g, bool over, bool down) override;
    bool roundLeft, roundRight;
};

// A choice parameter's few values side by side, as the top bar's A/B: the one chosen amber.
class Segments : public juce::Component {
public:
    Segments(juce::RangedAudioParameter& choice, const juce::StringArray& labels);
    void setTooltip(const juce::String& tip);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Segment : public juce::Button {
    public:
        explicit Segment(const juce::String& name) : juce::Button(name) {}

    private:
        void paintButton(juce::Graphics& g, bool over, bool down) override;
    };
    void select(int index);

    juce::OwnedArray<Segment> segments;
    juce::ParameterAttachment attachment;
};

// A row of a card that opens more: an icon, a title (over a dim line, if any), a value, a chevron.
class SettingsRow : public juce::Button {
public:
    SettingsRow(juce::Path icon, const juce::String& title, const juce::String& line = {});
    static constexpr int kHeight = 40;        // without a line
    int heightFor(int width) const;            // with its line, wrapped to `width`
    void setValue(const juce::String& text);  // dim, before the chevron (About's version)
    void setCorners(bool top, bool bottom);   // which of the card's rounded corners it fills on hover

private:
    void paintButton(juce::Graphics& g, bool over, bool down) override;
    juce::Rectangle<float> textArea(juce::Rectangle<float> r) const;  // between the icon and the chevron
    juce::Path icon;
    juce::String line, value;
    bool roundTop = false, roundBottom = false;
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
    static constexpr int kWidth = 300, kPad = 16, kGroupGap = 12, kQualityRow = 46;
    void timerCallback() override;
    void showUpdates();  // the update notice, if updates has found a newer release
    int heightNeeded() const;
    void close();

    CpuMeter& cpu;
    juce::SharedResourcePointer<UpdateCheck> updates;
    UpdateCheck::State shownState{};
    juce::String labName;
    std::unique_ptr<juce::Component> top;
    juce::Label qualityLabel, cpuLabel;
    Segments quality;
    SettingsRow match, guts, about;
    Notice update, support;
    juce::Rectangle<int> soundCaption, soundCard, labCaption, labCard;
};

}  // namespace ui
