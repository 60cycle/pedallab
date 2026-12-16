// WahLab's display above the rocker, drawn over the rendered glass like a backlit amber LCD, with
// vectors in layout units (Screen.h). WahLabEditor::paintDisplay puts it together:
//   top:    the model (click for the list), or for a moment the control being turned (paintTitle)
//   middle: the resonant peak on a log scale over the model's heel-to-toe sweep (paintPeakRow)
//   bottom: input and output level meters, side by side
//   and, for a model with an extra knob, a row with its slider.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Screen.h"
#include "WahModel.h"

namespace ui {

// The display's rows; `extra` is empty unless the model has an extra knob.
struct WahDisplayRows {
    juce::Rectangle<float> top, mid, meters, extra;
};
WahDisplayRows wahDisplayRows(juce::Rectangle<float> glass, bool withExtra);

// The resonant peak `peakHz` (0: unknown) on a log scale, 100 Hz .. 5 kHz, over `model`'s
// heel-to-toe sweep moved by Range (`rangeShift`), and its frequency on the right; there BYPASS
// while the wah is off (`on` false).
void paintPeakRow(juce::Graphics& g, juce::Rectangle<float> row, const wah::WahModel& model, double peakHz,
                  double rangeShift, bool on, juce::Colour amber, juce::Colour dim);

}  // namespace ui
