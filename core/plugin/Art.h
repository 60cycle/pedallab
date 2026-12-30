// The rendered artwork a lab's editor is made of (plugins/<lab>/assets/pedal/build_pedal.py -- art,
// into plugin/art/<quality>/, installed beside the plugin: ArtFolder.h): a background image holding
// everything static, and for each moving part (rocker, knobs, toggles, footswitches) a set of
// pre-rendered frames of a small patch of it. Positions come from the art's manifest, which the
// plugin holds (BinaryData), in art pixels. On screen every picture is resampled once, to its size
// there, and from then on copied (Fitted). Compiled into each plugin, against its own BinaryData.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <vector>

#include "ArtFolder.h"

namespace ui {

ArtFolder findArt(const juce::String& lab);  // the art this plugin was built with, on this computer
// A picture of the art, RGB or (opaque) ARGB; invalid if missing.
juce::Image loadImage(const juce::File& file, juce::Image::PixelFormat pixels = juce::Image::RGB);
juce::var loadManifest();  // the art's manifest.json, as built in
juce::Rectangle<int> rectOf(const juce::var& layer);  // a manifest layer's rect, in art pixels
float radiusOf(const juce::var& layer);  // its corner radius (the display glass's), in art pixels; 0 if none
int frameFor(float proportion, int frames);           // the frame for a control at 0..1

// Replacement for the hardware baked into the background when a control is unavailable: a knob's,
// or with the frame of it up (`switchUp`) a toggle's. A knob's `bare` frame, if its art has one,
// shows the spot without it: no panel is painted over the knob.
juce::Image tapedControl(const juce::Image& background, juce::Rectangle<int> rect, const juce::Image& switchUp,
                         const juce::Image& bare);

// A picture of the art at the size it has on screen: a pixel of it is one there, its top left at
// `at` (from the editor's).
struct Fitted {
    juce::Image image;
    juce::Point<int> at;
};
// `art`, its top left at `position` in art pixels, resampled to where `toPixels` puts it on screen.
Fitted fit(const juce::Image& art, juce::Point<int> position, const juce::AffineTransform& toPixels);

// One animated patch: `frames` JPEG XL files of `rect` (art pixels) in the art's folder, read and
// decoded on demand.
class Layer {
public:
    Layer() = default;
    Layer(const juce::File& art, const juce::String& name, const juce::var& layer, int featherPixels);
    juce::Rectangle<int> rect;
    int frames = 0;
    int feather = 1;  // art pixels
    // A frame (clamped), its edges feathered so patches blend in: as rendered, and on screen.
    // Decoding one takes longer than all the rest of a repaint, so those on screen are kept.
    juce::Image art(int index);
    const Fitted& frame(int index, const juce::AffineTransform& toPixels);

private:
    juce::File folder;
    juce::String name;
    juce::Image decoded;  // the last one art() gave, for a window being resized
    int decodedIndex = -1;
    std::map<int, Fitted> kept;  // frame()'s, by index, all fitted with keptAt
    juce::AffineTransform keptAt;
};

// A lamp in the photo that shines at any brightness: a layer of it lit by itself, a frame for each
// of its `levels` (0..1, rising). Only the light it adds to the background is kept, so lamps whose
// patches overlap shine over each other.
class Lamp {
public:
    Lamp(const Layer& lit, const juce::var& levels);
    juce::Rectangle<int> rect() const { return layer.rect; }
    // Its light at `level` (above 0) on screen, to lay over the photo.
    const Fitted& light(float level, const juce::Image& background, const juce::AffineTransform& toPixels);

private:
    const Fitted& lightOf(int index, const juce::Image& background);

    Layer layer;
    std::vector<float> levels;
    std::vector<Fitted> lights;  // by level, on screen, as they are first needed
    juce::AffineTransform shownAt;
    Fitted mixed;  // light()'s, between two of them
};

}  // namespace ui
