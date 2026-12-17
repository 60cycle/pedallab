// "Match DRIVE to your guitar?", in a callout from the gear's row or from a click on the display's
// IN (DriveMatch.h). The player's pickups are picked in it (PickupChoice: SOURCE, as the pedal's
// switch). It listens from the moment it opens, as the player's hands are on the guitar:
// the glass shows the level coming in, the loudest so far and the DRIVE it would give, and fills
// while there is playing (a pause waits). Heard enough, it sets DRIVE and remembers the level for
// this computer, and says what it did: Undo puts both back, Done closes. A clip starts it over and
// says to turn the interface down; a guitar too quiet (or too hot) for DRIVE's range gets DRIVE's
// end and the advice to turn the interface up (or down), and Match again. Closed while listening
// (Cancel, Escape, a click outside), nothing changes.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <optional>

#include "DriveMatch.h"
#include "PeakMeter.h"

namespace ui {

// SOURCE as the player's pickups, in slots inside one outline as the top bar's A/B (the design
// system's SlotToggle): Single coil, Humbucker, Buffered, the one set lit. A click sets SOURCE as
// the pedal's switch does, DRIVE following it (driveMatch::followSource); SOURCE set elsewhere
// shows here too.
class PickupChoice : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kHeight = 34;
    explicit PickupChoice(juce::AudioProcessorValueTreeState& apvts);
    void pick(int sourceChoice);         // as a click: SOURCE's choice index (params::sourceParameter)
    std::function<void()> onDriveMoved;  // DRIVE followed a pick here

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    juce::String getTooltip() override;

private:
    juce::Rectangle<float> slotBounds(int slot) const;
    int slotAt(juce::Point<float> p) const;  // -1: between or outside the slots
    void setHover(int slot);

    juce::AudioProcessorValueTreeState& apvts;
    juce::ParameterAttachment attachment;
    int choice = 1;  // SOURCE's index
    int hover = -1;  // the slot under the mouse
};

class DriveMatchPanel : public juce::Component, private juce::Timer {
public:
    // `meter`: the input's level (LabProcessor::matchMeter), taken only here.
    DriveMatchPanel(juce::AudioProcessorValueTreeState& apvts, PeakMeter& meter);
    std::function<void()> onDriveSet;  // DRIVE moved here: the editor shows it

    void paint(juce::Graphics& g) override;

private:
    static constexpr int kWidth = 300, kPad = 16, kTop = 14, kListenGlass = 98, kResultGlass = 64;
    void timerCallback() override;
    void finish();  // heard enough: DRIVE set, the level remembered
    void undo();
    void again();
    void layOut();  // the page's text and size, its buttons
    void close();
    juce::String hint() const;
    juce::TextLayout dimText(const juce::String& text, float size) const;
    void paintListening(juce::Graphics& g, juce::Rectangle<float> glass) const;
    void paintResult(juce::Graphics& g, juce::Rectangle<float> glass) const;

    juce::AudioProcessorValueTreeState& apvts;
    PeakMeter& meter;
    MatchListener listener;
    PickupChoice pickups;
    double lastTick = 0.0;
    float shownDb = -100.0f;  // the level, falling slowly as the display's meters do

    struct Result {
        pedal::Source source;  // matched for
        float was, set, needed;
        std::optional<float> wasRemembered;
        int capped = 0;  // DRIVE at its end: 1 at the top (a quiet guitar), -1 at the bottom
    };
    std::optional<Result> result;  // the second page

    juce::String title, body, note, shownHint;
    juce::TextButton cancel{"Cancel"}, undoButton{"Undo"}, againButton{"Match again"}, done{"Done"};
    int bodyHeight = 0, glassY = 0, hintY = 0;
};

}  // namespace ui
