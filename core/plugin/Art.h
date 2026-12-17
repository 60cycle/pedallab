// The rendered artwork a lab's editor is made of (plugins/<lab>/assets/pedal/build_pedal.py --
// art, into plugin/art/<quality>/, built into the plugin's BinaryData): a background image holding
// everything static, and for each moving part (rocker, knobs, toggles, footswitches) a set of
// pre-rendered frames of a small patch of it. Positions come from the art's manifest, in art
// pixels. Compiled into each plugin, against its own BinaryData.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace ui {

juce::Image loadImage(const juce::String& file);  // from BinaryData; invalid if missing
juce::var loadManifest();  // the art's manifest.json
juce::Rectangle<int> rectOf(const juce::var& layer);  // a manifest layer's rect, in art pixels
float radiusOf(const juce::var& layer);  // its corner radius (the display glass's), in art pixels; 0 if none
int frameFor(float proportion, int frames);           // the frame for a control at 0..1

// Replacement for the hardware baked into the background when a control is unavailable. A knob's
// `bare` frame, if its art has one, shows the spot without it: no panel is painted over the knob.
juce::Image tapedControl(const juce::Image& background, juce::Rectangle<int> rect, const juce::Image* switchUp,
                         const juce::Image* bare = nullptr);

// One animated patch: `frames` JPEG XL files of `rect` (art pixels), decoded on demand.
class Layer {
public:
    Layer() = default;
    Layer(const juce::String& name, const juce::var& layer, int featherPixels);
    juce::Rectangle<int> rect;
    int frames = 0;
    const juce::Image& frame(int index);  // clamped; edges feathered so patches blend in

private:
    juce::String name;
    int feather = 1;
    std::map<int, juce::Image> cache;  // a few recently used frames
    std::vector<int> recent;
};

}  // namespace ui
