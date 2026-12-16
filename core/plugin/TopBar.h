// The bar over every lab's pedal, the same on each: the A/B slots, copying one into the other and
// blind mode on the left; the preset window in the middle (the preset playing, EDITED once
// changed, its model; the arrows or the wheel step through the list, a click opens it with saving,
// import and export); the settings gear on the right. Presets.h does the work, BlindTest.h the blind mode.
//
// It draws itself in units of a 52-high bar, 1:1 at the size every lab opens at (one scale for all
// pedals, PedalEditor), scaling with the window: the left group and the gear keep to the ends, the
// preset window centres between them, narrower if it must.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <memory>

#include "BlindTest.h"
#include "LabProcessor.h"

namespace ui {

// The preset list's look: the panels' dark grey, the model as a dim tag on the right.
struct MenuLook : juce::LookAndFeel_V4 {
    MenuLook();
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;
    void drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                    const juce::String& name) override;
    void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& tag, const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
};

class TopBar : public juce::Component, public juce::TooltipClient {
public:
    static constexpr float kHeight = 52.0f;  // in its units

    TopBar(LabProcessor& lab, BlindTest& blind);
    ~TopBar() override;

    std::function<void()> onSettings;                  // the gear
    std::function<void()> onBlind;                     // blind mode went on or off
    std::function<void(const juce::String&)> notify;   // a line to show for a moment
    juce::String settingsTip;                          // the gear's tooltip, the lab's

    void setScale(float s);                   // pixels per unit
    juce::Rectangle<int> gearBounds() const;  // in the bar
    void update();  // each frame: repaints what changed
    void toggleBlind();  // the blind button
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
    enum class Hit { none, slotA, slotB, copy, blind, prev, name, next, gear };
    float scale() const { return barScale; }
    juce::Rectangle<float> glassArea() const;  // the preset window, in bar units
    juce::Rectangle<float> area(Hit h) const;  // in bar units
    Hit hitAt(juce::Point<float> p) const;
    bool enabled(Hit h) const;
    void click(Hit h);
    void step(int by);
    void confirmCopy();  // asks, then copies the slot playing into the other
    void menuChosen(int id);
    void openSaveBox(bool rename);
    void importPresets();
    void exportPreset(bool all);
    void report(const juce::Result& r, const juce::String& done);

    void paintSlots(juce::Graphics& g) const;
    void paintCopy(juce::Graphics& g) const;
    void paintBlind(juce::Graphics& g) const;
    void paintWindow(juce::Graphics& g) const;
    void paintGear(juce::Graphics& g) const;

    LabProcessor& lab;
    Presets& presets;
    BlindTest& blind;
    MenuLook look;
    std::unique_ptr<juce::FileChooser> chooser;
    float barScale = 1.0f;
    Hit hover = Hit::none;
    bool menuOpen = false;
    juce::uint32 menuClosedAt = 0;  // when a click outside closed the list: the click on the window too
    int listChoice = -1;            // the preset clicked in the list
    float wheelAccum = 0.0f;        // smooth (trackpad) scrolling adds up to one step

    // What it shows, to repaint only on change.
    Presets::Slot shown;
    int shownActive = -1;
    bool shownBlind = false;
    std::array<int, 2> shownXY{};
    int frame = 0;

};

// The box for naming a preset, from the bar's menu: a new one (and whether it keeps the input),
// or yours renamed. In a callout.
class SaveBox : public juce::Component {
public:
    SaveBox(Presets& presets, bool rename);
    std::function<void(const juce::String& name, bool withInput)> onDone;
    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    void nameChanged();
    void commit();
    Presets& presets;
    const bool renaming;
    juce::String model;
    juce::Label title, nameLabel, hint;
    juce::TextEditor name;
    juce::ToggleButton withInput{"Store the input too (SOURCE, DRIVE)"};
    juce::TextButton cancel{"Cancel"}, ok{"Save"};
};

// A line over the pedal for a moment: what an action did, or why it couldn't.
class Toast : public juce::Component, private juce::Timer {
public:
    Toast() { setInterceptsMouseClicks(false, false); }
    void setScale(float s) { scale = s; }  // the bar's
    void show(const juce::String& text);
    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;
    juce::String text;
    float scale = 1.0f;
};

}  // namespace ui
