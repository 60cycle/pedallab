// The rendered artwork the editor is made of (assets/pedal/build_pedal.py, exported by
// assets/pedal/export_ui.py into plugin/ui/, built into BinaryData): a background image holding
// everything static, and for each moving part (rocker, knobs, toggles, footswitches) a set of
// pre-rendered frames of a small patch of it. Positions come from plugin/ui/manifest.json, in
// art pixels.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

namespace ui {

juce::Image loadImage(const juce::String& file);  // from BinaryData; invalid if missing
juce::var loadManifest();
juce::Rectangle<int> rectOf(const juce::var& layer);  // a manifest layer's rect, in art pixels
int frameFor(float proportion, int frames);           // the frame for a control at 0..1

// One animated patch: `frames` JPEGs of `rect` (art pixels), decoded on demand.
class Layer {
public:
    Layer() = default;
    Layer(const juce::String& name, juce::Rectangle<int> rect, int frames, int featherPixels);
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
