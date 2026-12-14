// What the editor draws over the rendered artwork with vectors, in layout units (the artwork's
// original 2370-wide coordinates, whatever its render resolution): the amber display above the
// rocker and the settings gear.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "WahModel.h"

namespace ui {

inline constexpr float kLayoutWidth = 2370.0f;

// The display's rows; `extra` is empty unless the model has an extra knob.
struct DisplayRows {
    juce::Rectangle<float> top, mid, meters, extra;
};
DisplayRows displayRows(juce::Rectangle<float> glass, bool withExtra);

// What the display shows.
struct DisplayState {
    const wah::WahModel* model = nullptr;  // with the dev panel's travel
    bool hover = false;                    // the mouse is over it (it opens the model menu)
    bool showingValue = false;             // a control is being turned: its name and value
    juce::String valueLabel, valueText;
    double peakHz = 0.0;  // resonant peak now; 0: unknown
    bool wahOn = true;
    double rangeShift = 1.0;               // what Range does to the sweep
    float meterInDb = -100.0f, meterOutDb = -100.0f;
    float extraKnob = 0.0f;                // the model's extra knob, 0..1
    bool extraKnobActive = false;          // under the mouse or dragged
};

// The screen above the rocker, drawn over the rendered glass like a backlit amber LCD:
//   top:    the model (click for the list), or for a moment the control being turned and its value
//   middle: the resonant peak on a log scale over the model's heel-to-toe sweep, with its frequency
//   bottom: input and output level meters
//   and, for a model with an extra knob, a row with its slider.
void paintDisplay(juce::Graphics& g, juce::Rectangle<float> glass, const DisplayState& state);

juce::Rectangle<float> gearArea();  // on the floor, top right
void paintGear(juce::Graphics& g, juce::Rectangle<float> disc, bool hover);

}  // namespace ui
