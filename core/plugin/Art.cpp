#include "Art.h"

#include <BinaryData.h>

namespace ui {

namespace {
constexpr int kCacheFrames = 6;

// A file of the art, by name, as the plugin's BinaryData holds it.
const char* resource(const juce::String& file, int& size) {
    const auto name = file.replaceCharacter('.', '_').replaceCharacter('-', '_');
    return BinaryData::getNamedResource(name.toRawUTF8(), size);
}
}  // namespace

juce::Image loadImage(const juce::String& file) {
    int size = 0;
    if (const char* data = resource(file, size)) return juce::ImageFileFormat::loadFrom(data, (size_t)size);
    return {};
}

juce::var loadManifest(const juce::String& file) {
    int size = 0;
    if (const char* data = resource(file, size)) return juce::JSON::parse(juce::String::fromUTF8(data, size));
    return {};
}

juce::Rectangle<int> rectOf(const juce::var& layer) {
    const auto r = layer["rect"];
    return r.isArray() && r.size() == 4 ? juce::Rectangle<int>((int)r[0], (int)r[1], (int)r[2], (int)r[3])
                                        : juce::Rectangle<int>();
}

float radiusOf(const juce::var& layer) { return (float)layer.getProperty("radius", 0.0); }

int frameFor(float proportion, int frames) {
    return juce::jlimit(0, juce::jmax(0, frames - 1), juce::roundToInt(proportion * (float)(frames - 1)));
}

Layer::Layer(const juce::String& n, juce::Rectangle<int> r, int f, int featherPixels)
    : rect(r), frames(f), name(n), feather(juce::jmax(1, featherPixels)) {}

const juce::Image& Layer::frame(int index) {
    index = juce::jlimit(0, juce::jmax(0, frames - 1), index);
    if (auto it = cache.find(index); it != cache.end()) return it->second;

    auto decoded = loadImage(name + "_" + juce::String(index).paddedLeft('0', 3) + ".jpg");
    juce::Image img(juce::Image::ARGB, juce::jmax(1, decoded.getWidth()), juce::jmax(1, decoded.getHeight()), true);
    if (decoded.isValid()) {
        // Soft alpha ramp at the edges: any render noise difference to the background fades out.
        const int w = img.getWidth(), h = img.getHeight();
        juce::Image::BitmapData src(decoded, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst(img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y) {
            const int dy = juce::jmin(y, h - 1 - y);
            for (int x = 0; x < w; ++x) {
                const int d = juce::jmin(dy, x, w - 1 - x);
                const float a = juce::jmin(1.0f, (float)d / (float)feather);
                dst.setPixelColour(x, y, src.getPixelColour(x, y).withAlpha(a));
            }
        }
    }
    recent.push_back(index);
    if ((int)recent.size() > kCacheFrames) {
        cache.erase(recent.front());
        recent.erase(recent.begin());
    }
    return cache[index] = img;
}

}  // namespace ui
