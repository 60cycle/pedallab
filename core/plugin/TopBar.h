// The bar over every lab's pedal, the same on each: the A/B slots, copying one into the other and
// blind mode on the left; the preset window in the middle (the preset playing, EDITED once
// changed, its model; the arrows or the wheel step through the list, a click opens it with saving,
// import and export: PresetMenu.cpp, its boxes Dialogs.h); the settings gear on the right, and
// left of it, when a newer PedalLab is out, a tag saying so (UpdateCheck.h; a click opens the
// settings, with its Download) and in a Dev build DEV.
// Presets.h and AbSlots.h do the work, BlindTest.h the blind mode.
//
// The same size on every lab and at any window size, 52 px high: the left group and the gear keep
// to the ends, the preset window centres between them, narrower if the window is.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <memory>

#include "BlindTest.h"
#include "Controls.h"
#include "LabProcessor.h"
#include "Look.h"
#include "UpdateCheck.h"

namespace ui {

class TopBar : public juce::Component, public juce::TooltipClient {
public:
    static constexpr int kHeight = 52;

    TopBar(LabProcessor& lab, BlindTest& blind);
    ~TopBar() override;

    std::function<void()> onSettings;                  // the gear, and the update tag
    std::function<void()> onBlind;                     // blind mode went on or off
    std::function<void(const juce::String&)> notify;   // a line to show for a moment
    juce::String settingsTip;                          // the gear's tooltip, the lab's

    juce::Rectangle<int> gearBounds() const;  // in the bar
    void update();  // each frame: repaints what changed
    void toggleBlind();  // the blind button
    void confirmCopy();  // the copy button: asks, then copies the slot playing into the other
    // The preset list, under the preset window; `parent`: in that component, not a window of its
    // own (editorshot's picture of it).
    void showMenu(juce::Component* parent = nullptr);

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    juce::String getTooltip() override;

private:
    enum class Hit { none, slotA, slotB, copy, blind, prev, name, next, update, gear };
    juce::Rectangle<float> glassArea() const;  // the preset window
    juce::Rectangle<float> devTag() const;     // a Dev build's DEV (DevBuild.h)
    juce::Rectangle<float> updateTag() const;  // "9.9.0 OUT" while a newer release is out
    juce::Rectangle<float> area(Hit h) const;
    Hit hitAt(juce::Point<float> p) const;
    bool enabled(Hit h) const;
    void click(Hit h);
    void step(int by);
    void refreshNow();  // repaints what changed, now: update()'s check without waiting for its frame

    // The menu's (PresetMenu.cpp).
    void menuChosen(int id);
    void openSaveBox(bool rename);
    void importPresets();
    void exportPreset(bool all);
    void report(const juce::Result& r, const juce::String& done);  // shows `done`, or why it failed

    void paintSlots(juce::Graphics& g) const;
    void paintCopy(juce::Graphics& g) const;
    void paintBlind(juce::Graphics& g) const;
    void paintWindow(juce::Graphics& g) const;
    void paintDev(juce::Graphics& g) const;
    void paintUpdate(juce::Graphics& g) const;
    void paintGear(juce::Graphics& g) const;

    LabProcessor& lab;
    juce::SharedResourcePointer<UpdateCheck> updates;
    Presets& presets;
    AbSlots& slots;
    BlindTest& blind;
    Look look;  // the preset menu's
    std::unique_ptr<juce::FileChooser> chooser;
    Hit hover = Hit::none;
    bool menuOpen = false;
    juce::uint32 menuClosedAt = 0;  // when a click outside closed the list: the click on the window too
    int listChoice = -1;            // the preset clicked in the list
    WheelSteps wheelSteps;

    // What it shows, to repaint only on change.
    AbSlots::Slot shown;
    int shownActive = -1;
    bool shownUpdate = false;  // the update tag
    bool shownBlind = false;
    std::array<int, 2> shownXY{};
    int frame = 0;
};

}  // namespace ui
