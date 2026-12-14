// What every lab's editor draws over its rendered artwork with vectors, in layout units (the
// artwork's original 2370-wide coordinates, whatever its render resolution): the dark glass of
// its display lit like a backlit amber LCD, the text and level meters on it, and the settings gear.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

inline constexpr float kLayoutWidth = 2370.0f;

// Glowing text: the glyph outline, a soft halo of its colour behind it, then the fill.
void glowText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> box, float height, bool bold,
              juce::Justification just, juce::Colour colour);

// The display's dark glass: near-black, a faint warm backlight rising from the bottom, inner
// shadow at the top, and its lit edge (amber while the mouse is over it).
void paintGlass(juce::Graphics& g, juce::Rectangle<float> glass, juce::Colour amber, bool hover);

// A faint reflection across the top half of the glass: drawn last, over what the display shows.
void paintReflection(juce::Graphics& g, juce::Rectangle<float> glass);

// A level meter, -60 .. 0 dBFS, segmented like an LED bar: its name, the bar, the level in dB.
void paintMeter(juce::Graphics& g, juce::Rectangle<float> box, const char* name, float db, juce::Colour amber,
                juce::Colour dim);

// A control on the display, drawn like a meter: its name, a bar lit to its position (0..1),
// its value. `nameColour`: brighter while the mouse is on it.
void paintSetting(juce::Graphics& g, juce::Rectangle<float> box, const juce::String& name, float position,
                  const juce::String& value, juce::Colour amber, juce::Colour nameColour);

juce::Rectangle<float> gearArea();  // on the floor, top right
void paintGear(juce::Graphics& g, juce::Rectangle<float> disc, bool hover);

}  // namespace ui
