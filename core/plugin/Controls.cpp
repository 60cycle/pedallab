#include "Controls.h"

#include <cmath>

namespace ui {

int WheelSteps::take(const juce::MouseWheelDetails& wheel) {
    const float dy = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    if (juce::exactlyEqual(dy, 0.0f)) return 0;
    if (wheel.isSmooth) {
        if ((dy > 0.0f) != (sum > 0.0f)) sum = 0.0f;  // direction changed
        sum += dy;
        constexpr float stepSize = 0.25f;
        if (std::abs(sum) < stepSize) return 0;
    }
    const int step = (wheel.isSmooth ? sum : dy) > 0.0f ? -1 : 1;
    sum = 0.0f;
    return step;
}

void HiddenSlider::mouseUp(const juce::MouseEvent& e) {
    juce::Slider::mouseUp(e);
    if (onClick && e.mouseWasClicked() && !e.mods.isPopupMenu()) onClick();
}

void setUpArtSlider(juce::Slider& s) {
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setScrollWheelEnabled(true);
    s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void setUpDisplaySlider(juce::Slider& s) {
    s.setSliderStyle(juce::Slider::LinearHorizontal);
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    s.setScrollWheelEnabled(true);
    s.setVelocityBasedMode(false);
    s.setSliderSnapsToMousePosition(false);
}

Toggle::Toggle(juce::RangedAudioParameter& param)
    : positions(juce::jlimit(2, 3, param.getNumSteps())),
      attachment(param, [this](float v) {
          current = juce::jlimit(0, positions - 1, juce::roundToInt(v));
          if (onMoved) onMoved(userMove);
      }) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

void Toggle::moveTo(int target) {
    target = juce::jlimit(0, positions - 1, target);
    if (target == current) return;
    userMove = true;
    attachment.setValueAsCompleteGesture((float)target);
    userMove = false;
}

void Toggle::mouseDown(const juce::MouseEvent&) { dragStart = current; }

void Toggle::mouseDrag(const juce::MouseEvent& e) {
    // up = toward the top position, one step per position's share of the toggle's height
    const float step = juce::jmax(8.0f, (float)getHeight() / (float)positions);
    moveTo(dragStart + juce::roundToInt((float)e.getDistanceFromDragStartY() / step));
}

void Toggle::mouseUp(const juce::MouseEvent& e) {
    if (!e.mouseWasClicked()) return;  // it was a drag
    // vertical toggle: top, (middle,) bottom (the LEDs beside it are clickable too)
    moveTo((int)(e.position.y / (float)getHeight() * (float)positions));
}

void Toggle::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) {
    // wheel up = toward the top position, one position per notch
    if (const int by = wheelSteps.take(wheel)) moveTo(current + by);
}

Footswitch::Footswitch(juce::RangedAudioParameter& param, bool isMomentary)
    : attachment(param, [this](float v) {
          on = v > 0.5f;
          if (onChanged) onChanged(userMove);
      }),
      momentary(isMomentary) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

int Footswitch::advanceFrame() {
    // Complete even a short tap. Each depth has a pair of frames for the LED.
    if (descending) {
        depth = juce::jmin(4, depth + 1);
        descending = depth < 4;
    } else if (!held && depth > 0) {
        --depth;
    }
    return 2 * depth + (on ? 1 : 0);
}

void Footswitch::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu() || !e.mods.isLeftButtonDown()) return;
    held = descending = true;
    if (momentary) set(true);
}

void Footswitch::set(bool nowOn) {
    userMove = true;
    attachment.setValueAsCompleteGesture(nowOn ? 1.0f : 0.0f);
    userMove = false;
}

void Footswitch::mouseUp(const juce::MouseEvent& e) {
    if (!held) return;
    held = false;
    if (momentary) {
        set(false);
        return;
    }
    if (!getLocalBounds().contains(e.getPosition()) || e.mods.isPopupMenu()) {
        descending = false;
        return;
    }
    set(!on);
}

}  // namespace ui
