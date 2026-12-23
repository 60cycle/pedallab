// What every lab's editor draws over its rendered artwork with vectors, in layout units (the
// artwork's original 2370-wide coordinates, whatever its render resolution; they span the pedal's
// frame, not floor added on its right): the dark glass of its display lit like a backlit amber
// LCD, and the text and level meters on it.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

inline constexpr float kLayoutWidth = 2370.0f;
inline constexpr float kGlow = 10.0f;  // how far text's halo reaches round it

// Glowing text: the glyph outline, a soft halo of its colour behind it, then the fill. Nothing
// where the area being painted leaves it out.
void glowText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> box, float height, bool bold,
              juce::Justification just, juce::Colour colour);

// The display's dark glass: near-black, a faint warm backlight rising from the bottom, inner
// shadow at the top, and its lit edge (amber while the mouse is over it). `corner`: the rendered
// glass's corner radius (Art.h radiusOf), in layout units.
void paintGlass(juce::Graphics& g, juce::Rectangle<float> glass, float corner, juce::Colour amber, bool hover);

// A faint reflection across the top half of the glass: drawn last, over what the display shows.
void paintReflection(juce::Graphics& g, juce::Rectangle<float> glass, float corner);

// A level meter, -60 .. 0 dBFS, segmented like an LED bar: its name, the bar, the level in dB.
void paintMeter(juce::Graphics& g, juce::Rectangle<float> box, const char* name, float db, juce::Colour amber,
                juce::Colour dim, int segments = 12, float textHeight = 20.0f);

// A knob on the display (a model's extra knob: WahLab's Contour, a fuzz's Tone): its name in
// `nameWidth`, a lit track with a dot at its position (0..1) to drag, the position in percent.
// `active`: under the mouse or dragged (the name lights up, the dot brightens).
void paintSlider(juce::Graphics& g, juce::Rectangle<float> row, float nameWidth, const juce::String& name,
                 float position, bool active, juce::Colour amber, juce::Colour dim);

// A value that moves by itself (PhaseLab's sweep): its name in `nameWidth`, a dim track with a
// dot at its position (0..1), and `value` (its rate) on the right.
void paintSweep(juce::Graphics& g, juce::Rectangle<float> row, float nameWidth, const juce::String& name,
                float position, const juce::String& value, juce::Colour amber, juce::Colour dim);

}  // namespace ui
