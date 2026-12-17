// The editors' icons: drawn in a 16-unit square (the gear: any square), stroked 1.6 wide with
// round caps and joins (stroke()), in the panels' colours (Theme.h). The top bar's and the
// settings callout's.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <utility>

namespace ui::icons {

// A 16-unit icon fitted to `box`.
inline juce::AffineTransform place(juce::Rectangle<float> box) {
    return juce::AffineTransform::scale(box.getWidth() / 16.0f).translated(box.getX(), box.getY());
}

inline void stroke(juce::Graphics& g, const juce::Path& icon, juce::Rectangle<float> box, float width = 1.6f) {
    g.strokePath(icon, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 place(box));
}

inline juce::Path copy() {
    juce::Path p;
    p.addRoundedRectangle(5.5f, 5.5f, 8.0f, 8.0f, 1.5f);
    p.startNewSubPath(2.5f, 10.5f);
    p.lineTo(2.5f, 2.5f);
    p.lineTo(10.5f, 2.5f);
    return p;
}

inline juce::Path arrow() {
    juce::Path p;
    p.startNewSubPath(2.5f, 8.0f);
    p.lineTo(13.5f, 8.0f);
    p.startNewSubPath(9.5f, 4.0f);
    p.lineTo(13.5f, 8.0f);
    p.lineTo(9.5f, 12.0f);
    return p;
}

inline juce::Path eyeOff() {
    juce::Path p;
    p.startNewSubPath(1.5f, 8.0f);
    p.cubicTo(3.5f, 4.6f, 5.8f, 3.5f, 8.0f, 3.5f);
    p.cubicTo(10.2f, 3.5f, 12.5f, 4.6f, 14.5f, 8.0f);
    p.cubicTo(12.5f, 11.4f, 10.2f, 12.5f, 8.0f, 12.5f);
    p.cubicTo(5.8f, 12.5f, 3.5f, 11.4f, 1.5f, 8.0f);
    p.closeSubPath();
    p.addEllipse(6.0f, 6.0f, 4.0f, 4.0f);
    p.startNewSubPath(2.5f, 2.5f);
    p.lineTo(13.5f, 13.5f);
    return p;
}

// Three sliders: the Guts, the circuit's parts.
inline juce::Path sliders() {
    juce::Path p;
    auto line = [&p](float x0, float x1, float y) {
        p.startNewSubPath(x0, y);
        p.lineTo(x1, y);
    };
    line(2.0f, 8.2f, 4.0f), line(11.8f, 14.0f, 4.0f);
    line(2.0f, 4.2f, 8.0f), line(7.8f, 14.0f, 8.0f);
    line(2.0f, 10.2f, 12.0f), line(13.8f, 14.0f, 12.0f);
    for (auto [x, y] : {std::pair{10.0f, 4.0f}, {6.0f, 8.0f}, {12.0f, 12.0f}}) p.addEllipse(x - 1.8f, y - 1.8f, 3.6f, 3.6f);
    return p;
}

// An i in a circle: About.
inline juce::Path info() {
    juce::Path p;
    p.addEllipse(1.5f, 1.5f, 13.0f, 13.0f);
    p.startNewSubPath(8.0f, 7.3f);
    p.lineTo(8.0f, 11.3f);
    p.startNewSubPath(8.0f, 4.8f);
    p.lineTo(8.0f, 4.9f);
    return p;
}

// A turn back: a value back to the model's.
inline juce::Path reset() {
    juce::Path p;
    p.addCentredArc(8.0f, 8.0f, 5.5f, 5.5f, 0.0f, -1.28f, 4.11f, true);  // from the left, clockwise, to the lower left
    p.startNewSubPath(3.0f, 2.5f);
    p.lineTo(3.0f, 6.5f);
    p.lineTo(7.0f, 6.5f);
    return p;
}

// A row's ›: it opens more.
// An expression pedal from above: the treadle, its two grips, the floor.
inline juce::Path pedal() {
    juce::Path p;
    p.startNewSubPath(5.5f, 2.5f);
    p.lineTo(10.5f, 2.5f);
    p.lineTo(11.5f, 13.5f);
    p.lineTo(4.5f, 13.5f);
    p.closeSubPath();
    p.startNewSubPath(7.0f, 5.0f);
    p.lineTo(7.0f, 10.5f);
    p.startNewSubPath(9.0f, 5.0f);
    p.lineTo(9.0f, 10.5f);
    p.startNewSubPath(3.0f, 13.5f);
    p.lineTo(13.0f, 13.5f);
    return p;
}

// A screen: playing with the mouse.
inline juce::Path screen() {
    juce::Path p;
    p.addRoundedRectangle(1.5f, 3.0f, 13.0f, 8.5f, 1.5f);
    p.startNewSubPath(6.0f, 14.0f);
    p.lineTo(10.0f, 14.0f);
    return p;
}

// Two arrows swapping: Invert.
inline juce::Path swap() {
    juce::Path p;
    p.startNewSubPath(2.5f, 5.5f);
    p.lineTo(12.5f, 5.5f);
    p.startNewSubPath(10.0f, 3.0f);
    p.lineTo(12.5f, 5.5f);
    p.lineTo(10.0f, 8.0f);
    p.startNewSubPath(13.5f, 10.5f);
    p.lineTo(3.5f, 10.5f);
    p.startNewSubPath(6.0f, 8.0f);
    p.lineTo(3.5f, 10.5f);
    p.lineTo(6.0f, 13.0f);
    return p;
}

inline juce::Path chevron() {
    juce::Path p;
    p.startNewSubPath(6.0f, 3.5f);
    p.lineTo(10.5f, 8.0f);
    p.lineTo(6.0f, 12.5f);
    return p;
}

// A burst of waveform: matching DRIVE to the guitar.
inline juce::Path wave() {
    juce::Path p;
    p.startNewSubPath(1.5f, 8.0f);
    for (auto [x, y] : {std::pair{4.0f, 8.0f}, {5.5f, 3.5f}, {7.5f, 12.5f}, {9.5f, 1.5f}, {11.5f, 14.5f}, {13.0f, 8.0f},
                        {14.5f, 8.0f}})
        p.lineTo(x, y);
    return p;
}

// A steaming cup: support on Ko-fi.
inline juce::Path cup() {
    juce::Path p;
    p.startNewSubPath(2.5f, 5.5f);
    p.lineTo(11.0f, 5.5f);
    p.lineTo(11.0f, 10.0f);
    p.quadraticTo(11.0f, 13.0f, 8.0f, 13.0f);
    p.lineTo(5.5f, 13.0f);
    p.quadraticTo(2.5f, 13.0f, 2.5f, 10.0f);
    p.closeSubPath();
    p.startNewSubPath(11.0f, 6.5f);
    p.lineTo(12.0f, 6.5f);
    p.quadraticTo(14.0f, 6.5f, 14.0f, 8.5f);
    p.quadraticTo(14.0f, 10.5f, 12.0f, 10.5f);
    p.lineTo(11.0f, 10.5f);
    for (float x : {5.5f, 8.0f}) {
        p.startNewSubPath(x, 1.5f);
        p.lineTo(x, 3.5f);
    }
    return p;
}

// The settings gear, filled, in `r`.
inline juce::Path gear(juce::Rectangle<float> r) {
    const auto c = r.getCentre();
    const float ro = r.getWidth() * 0.5f, ri = ro * 0.74f;
    constexpr int kTeeth = 8;
    juce::Path gear;
    for (int i = 0; i < kTeeth * 2; ++i) {
        const float a0 = juce::MathConstants<float>::twoPi * (float)i / (float)(kTeeth * 2);
        const float a1 = juce::MathConstants<float>::twoPi * (float)(i + 1) / (float)(kTeeth * 2);
        const float rad = i % 2 == 0 ? ro : ri;
        const auto p0 = c.getPointOnCircumference(rad, a0), p1 = c.getPointOnCircumference(rad, a1);
        if (i == 0) gear.startNewSubPath(p0);
        else gear.lineTo(p0);
        gear.lineTo(p1);
    }
    gear.closeSubPath();
    gear.addEllipse(juce::Rectangle<float>(ro * 0.8f, ro * 0.8f).withCentre(c));
    gear.setUsingNonZeroWinding(false);
    return gear;
}

}  // namespace ui::icons
