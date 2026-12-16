// The editors' tooltips, drawn like the display's glass: a dark rounded box, the control's name in
// amber capitals, its text, the choices it switches between as a list, and how to use it in a dim
// footer. A tooltip stays one plain string; its parts are read from how the labs write them:
//
//   "Source: what feeds the pedal. BUF = a buffered signal, SC = a single coil. Drag or click."
//
// The title: a name of a word or two before the first colon. Choices: "KEY = what, KEY = what"
// or "KEY: what." sentences, the keys in capitals as printed on the pedal. The hint: the
// sentences at the end that start with a gesture (Drag, Click, Double-click, Turn it, Scroll).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Look.h"

namespace ui {

// The editor's tooltip window, in that look; over the editor, as its child.
class Tooltips : public juce::TooltipWindow {
public:
    explicit Tooltips(juce::Component* parent);
    ~Tooltips() override;

private:
    struct Look : ui::Look {
        juce::Rectangle<int> getTooltipBounds(const juce::String& tip, juce::Point<int> pos,
                                              juce::Rectangle<int> parentArea) override;
        void drawTooltip(juce::Graphics&, const juce::String& tip, int width, int height) override;
    } look;
};

}  // namespace ui
