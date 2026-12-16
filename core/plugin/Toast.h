// A line over the pedal for a moment: what an action did, or why it couldn't.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

namespace ui {

class Toast : public juce::Component, private juce::Timer {
public:
    Toast() { setInterceptsMouseClicks(false, false); }

    void show(const juce::String& line) {
        text = line;
        setVisible(true);
        repaint();
        startTimer(2600);
    }

    void paint(juce::Graphics& g) override {
        const auto f = font(13.0f, false);
        const float w = juce::jmin((float)getWidth() - 20.0f, textWidth(f, text) + 36.0f);
        const float h = 36.0f;
        const auto r = juce::Rectangle<float>(((float)getWidth() - w) / 2.0f, (float)getHeight() - h - 4.0f, w, h);
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.fillRoundedRectangle(r.translated(0.0f, 3.0f), h / 2.0f);
        g.setColour(kRaised);
        g.fillRoundedRectangle(r, h / 2.0f);
        g.setColour(kLine);
        g.drawRoundedRectangle(r.reduced(0.5f), h / 2.0f, 1.0f);
        g.setColour(kText);
        g.setFont(f);
        g.drawText(text, r.reduced(18.0f, 0.0f), juce::Justification::centred, true);
    }

private:
    void timerCallback() override {
        stopTimer();
        setVisible(false);
    }

    juce::String text;
};

}  // namespace ui
