// The editors' controls. They draw nothing: the rendered art underneath is what they look like
// (see Art.h), and the editor picks its frames from their values.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace ui {

// The wheel in whole steps: -1 a notch up, 1 a notch down, 0 none yet. A trackpad's smooth
// scrolling adds up to a step, starting over when it turns.
class WheelSteps {
public:
    int take(const juce::MouseWheelDetails& wheel);

private:
    float sum = 0.0f;
};

// A slider with no look of its own.
class HiddenSlider : public juce::Slider {
public:
    using juce::Slider::Slider;
    void paint(juce::Graphics&) override {}
    std::function<void()> onClick;  // click without dragging
    void mouseUp(const juce::MouseEvent& e) override;
};

// Sets up a slider the art stands in for (a knob, the rocker): no text box, the wheel turns it,
// the hand shows it is a control.
void setUpArtSlider(juce::Slider& s);

// Sets up a slider over a row of the display (Screen.h paintSlider): dragged left and right from
// where it is, or scrolled.
void setUpDisplaySlider(juce::Slider& s);

// A toggle on a choice parameter, a position per choice, the first at the top: 3-way (Source:
// BUF / SC / HB) or 2-way (Mode). Drag up or down to flip it a position at a time, scroll the
// wheel, or click where the position is (the top, middle or bottom of it).
class Toggle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit Toggle(juce::RangedAudioParameter& param);
    int index() const { return current; }
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    std::function<void(bool byUser)> onMoved;

private:
    void moveTo(int target);
    const int positions;  // 2 or 3
    juce::ParameterAttachment attachment;
    int current = 0;
    int dragStart = 0;  // position when the drag began
    bool userMove = false;
    WheelSteps wheelSteps;
};

// A footswitch on a bool parameter. Latching: click to toggle. Momentary: on while held down.
class Footswitch : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit Footswitch(juce::RangedAudioParameter& param, bool momentary = false);
    bool isOn() const { return on; }
    // The frame to show next: the switch travels down while pressed (a whole press even for a
    // short tap) and back up, the LED lit or not.
    int advanceFrame();
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    std::function<void(bool byUser)> onChanged;

private:
    void set(bool nowOn);  // as the user
    juce::ParameterAttachment attachment;
    const bool momentary;
    bool on = false, userMove = false;
    bool held = false, descending = false;
    int depth = 0;
};

// Transparent hit area for artwork painted by the editor.
class ClickArea : public juce::Component, public juce::SettableTooltipClient {
public:
    ClickArea() { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void mouseEnter(const juce::MouseEvent&) override {
        if (onHover) onHover();
    }
    void mouseExit(const juce::MouseEvent&) override {
        if (onHover) onHover();
    }
    void mouseMove(const juce::MouseEvent&) override {
        if (onMove) onMove();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (e.mouseWasClicked() && onClick) onClick();
    }
    // The tooltip where the mouse is, if `tipHere` gives one; else the one set.
    juce::String getTooltip() override {
        if (tipHere)
            if (auto tip = tipHere(); tip.isNotEmpty()) return tip;
        return SettableTooltipClient::getTooltip();
    }
    std::function<void()> onClick, onHover, onMove;
    std::function<juce::String()> tipHere;
};

}  // namespace ui
