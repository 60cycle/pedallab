#include "Art.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>

#include <BinaryData.h>
#include <jxl/decode_cxx.h>
#include <jxl/thread_parallel_runner_cxx.h>

#include "Theme.h"

namespace ui {

namespace {
// What a layer keeps of its frames at most: all 64 of the speed pedal, the largest, in a window as
// it opens on a screen at 200 %. In a larger window it keeps fewer.
constexpr int kKeptBytes = 192 << 20;

// libjxl hands the decoded pixels over a run of a row at a time: into the image's bitmap.
template <typename Pixel>
void writePixels(void* bitmap, size_t x, size_t y, size_t count, const void* rgb) {
    auto& dst = *static_cast<juce::Image::BitmapData*>(bitmap);
    auto* src = static_cast<const juce::uint8*>(rgb);
    for (size_t i = 0; i < count; ++i, src += 3)
        reinterpret_cast<Pixel*>(dst.getPixelPointer((int)(x + i), (int)y))->setARGB(255, src[0], src[1], src[2]);
}

// A JPEG XL file of the art (export_art.py), which JUCE cannot read, as an RGB or (opaque) ARGB
// image; invalid if it is none. On a thread per core, up to 8: on one, a speed pedal frame took
// twice as long as the JPEG it replaced, on 4 less. Threads of its own for each file cost nothing
// measurable, and two editors may decode at once.
juce::Image decodeJxl(const char* data, size_t size, juce::Image::PixelFormat pixels) {
    const auto dec = JxlDecoderMake(nullptr);
    const auto runner = JxlThreadParallelRunnerMake(nullptr, (size_t)juce::jlimit(1, 8, juce::SystemStats::getNumPhysicalCpus()));
    if (dec == nullptr || runner == nullptr
        || JxlDecoderSetParallelRunner(dec.get(), JxlThreadParallelRunner, runner.get()) != JXL_DEC_SUCCESS
        || JxlDecoderSubscribeEvents(dec.get(), JXL_DEC_BASIC_INFO | JXL_DEC_FULL_IMAGE) != JXL_DEC_SUCCESS)
        return {};
    JxlDecoderSetInput(dec.get(), reinterpret_cast<const uint8_t*>(data), size);
    JxlDecoderCloseInput(dec.get());
    const JxlPixelFormat format{3, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0};
    juce::Image image;
    std::optional<juce::Image::BitmapData> bitmap;
    for (;;) {
        switch (JxlDecoderProcessInput(dec.get())) {
            case JXL_DEC_BASIC_INFO: {
                JxlBasicInfo info;
                if (JxlDecoderGetBasicInfo(dec.get(), &info) != JXL_DEC_SUCCESS) return {};
                image = juce::Image(pixels, (int)info.xsize, (int)info.ysize, false);
                break;
            }
            case JXL_DEC_NEED_IMAGE_OUT_BUFFER:
                bitmap.emplace(image, juce::Image::BitmapData::writeOnly);
                if (JxlDecoderSetImageOutCallback(dec.get(), &format,
                                                  pixels == juce::Image::ARGB ? writePixels<juce::PixelARGB>
                                                                              : writePixels<juce::PixelRGB>,
                                                  &*bitmap) != JXL_DEC_SUCCESS)
                    return {};
                break;
            case JXL_DEC_FULL_IMAGE:
                break;
            case JXL_DEC_SUCCESS:
                bitmap.reset();  // writes the pixels back to the image
                return image;
            default:
                return {};
        }
    }
}

}  // namespace

juce::Image loadImage(const juce::File& file, juce::Image::PixelFormat pixels) {
    juce::MemoryBlock data;
    if (!file.loadFileAsData(data)) return {};
    return decodeJxl(static_cast<const char*>(data.getData()), data.getSize(), pixels);
}

ArtFolder findArt(const juce::String& lab) {
    return ::findArt(lab, {BinaryData::manifest_json, (size_t)BinaryData::manifest_jsonSize}, artFolders());
}

juce::var loadManifest() {
    return juce::JSON::parse(juce::String::fromUTF8(BinaryData::manifest_json, BinaryData::manifest_jsonSize));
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

Layer::Layer(const juce::File& art, const juce::String& n, const juce::var& layer, int featherPixels)
    : rect(rectOf(layer)), frames((int)layer["frames"]), feather(juce::jmax(1, featherPixels)), folder(art), name(n) {}

juce::Image Layer::art(int index) {
    index = juce::jlimit(0, juce::jmax(0, frames - 1), index);
    if (index == decodedIndex) return decoded;
    decodedIndex = index;
    decoded = loadImage(folder.getChildFile(artFrameName(name, index)), juce::Image::ARGB);
    if (decoded.isNull()) return decoded;
    // Soft alpha ramp at the edges: any render noise difference to the background fades out.
    juce::Image::BitmapData data(decoded, juce::Image::BitmapData::readWrite);
    const int w = data.width, h = data.height;
    for (int y = 0; y < h; ++y) {
        const int dy = juce::jmin(y, h - 1 - y);
        for (int x = 0; x < w; ++x) {
            const int d = juce::jmin(dy, x, w - 1 - x);
            if (d >= feather) x = w - 1 - feather;  // opaque from here to the other edge
            else data.setPixelColour(x, y, data.getPixelColour(x, y).withAlpha((float)d / (float)feather));
        }
    }
    return decoded;
}

const Fitted& Layer::frame(int index, const juce::AffineTransform& toPixels) {
    index = juce::jlimit(0, juce::jmax(0, frames - 1), index);
    if (toPixels != keptAt) {
        kept.clear();
        keptAt = toPixels;
    }
    if (const auto it = kept.find(index); it != kept.end()) return it->second;
    auto& shown = kept[index] = fit(art(index), rect.getPosition(), toPixels);
    // Too many: the farthest from this one go, those a control passing through comes back to last.
    const int most = juce::jmax(1, kKeptBytes / juce::jmax(1, 4 * shown.image.getWidth() * shown.image.getHeight()));
    while ((int)kept.size() > most) {
        const auto first = kept.begin(), last = std::prev(kept.end());
        kept.erase(index - first->first > last->first - index ? first : last);
    }
    return shown;
}

Fitted fit(const juce::Image& art, juce::Point<int> position, const juce::AffineTransform& toPixels) {
    if (art.isNull()) return {};
    const auto area = (art.getBounds() + position).toFloat().transformedBy(toPixels).getSmallestIntegerContainer();
    juce::Image image(art.getFormat(), area.getWidth(), area.getHeight(), true);
    juce::Graphics g(image);
    if (!image.hasAlphaChannel()) g.fillAll(kBackdrop);  // where the art covers part of a pixel at its edge
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImageTransformed(art, juce::AffineTransform::translation(position.toFloat())
                                    .followedBy(toPixels)
                                    .translated(-area.getPosition().toFloat()));
    return {image, area.getPosition()};
}

namespace {
// What `lit`, a layer's frame at `at`, adds to the background, to lay over it: the least covering
// colour that gives the frame's. What render noise and compression differ by is left out.
juce::Image lightAdded(const juce::Image& lit, const juce::Image& background, juce::Point<int> at) {
    constexpr float kNoise = 3.0f;
    const auto area = lit.getBounds().getIntersection(background.getBounds() - at);
    if (area.isEmpty()) return {};
    juce::Image light(juce::Image::ARGB, lit.getWidth(), lit.getHeight(), true);
    const juce::Image::BitmapData from(lit, juce::Image::BitmapData::readOnly);
    const juce::Image::BitmapData off(background, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData to(light, juce::Image::BitmapData::writeOnly);
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x) {
            const auto& f = *reinterpret_cast<const juce::PixelARGB*>(from.getPixelPointer(x, y));
            const auto b = off.getPixelColour(x + at.x, y + at.y);
            const float under[] = {(float)b.getRed(), (float)b.getGreen(), (float)b.getBlue()};
            const float over[] = {(float)f.getRed(), (float)f.getGreen(), (float)f.getBlue()};
            const float edge = (float)f.getAlpha() / 255.0f;  // the frame's, feathered
            float added[3], most = 0.0f;
            for (int c = 0; c < 3; ++c) most = juce::jmax(most, added[c] = over[c] - edge * under[c]);
            if (most <= kNoise) continue;
            float alpha = 0.0f;
            for (int c = 0; c < 3; ++c) {
                added[c] *= (most - kNoise) / most;
                alpha = juce::jmax(alpha, added[c] / juce::jmax(1.0f, 255.0f - under[c]));
            }
            alpha = juce::jmin(1.0f, alpha);
            const auto channel = [&](int c) {
                return (juce::uint8)juce::roundToInt(juce::jlimit(0.0f, 255.0f * alpha, added[c] + alpha * under[c]));
            };
            reinterpret_cast<juce::PixelARGB*>(to.getPixelPointer(x, y))
                ->setARGB((juce::uint8)juce::roundToInt(255.0f * alpha), channel(0), channel(1), channel(2));
        }
    return light;
}

// `a` and `b`, of one size, mixed: `share` (0..1) of b. A null `a` is darkness.
juce::Image mix(const juce::Image& a, const juce::Image& b, float share) {
    juce::Image out(juce::Image::ARGB, b.getWidth(), b.getHeight(), false);
    const int s = juce::jlimit(0, 256, juce::roundToInt(256.0f * share));
    const juce::Image::BitmapData to(out, juce::Image::BitmapData::writeOnly), one(b, juce::Image::BitmapData::readOnly);
    std::optional<juce::Image::BitmapData> zero;
    if (a.isValid()) zero.emplace(a, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < out.getHeight(); ++y) {
        auto* d = to.getLinePointer(y);
        const auto *p = zero ? zero->getLinePointer(y) : nullptr, *q = one.getLinePointer(y);
        for (int i = 0; i < 4 * out.getWidth(); ++i) d[i] = (juce::uint8)(((p != nullptr ? p[i] * (256 - s) : 0) + q[i] * s) >> 8);
    }
    return out;
}
}  // namespace

Lamp::Lamp(const Layer& lit, const juce::var& manifestLevels) : layer(lit) {
    for (int k = 0; k < manifestLevels.size(); ++k) levels.push_back((float)manifestLevels[k]);
    levels.resize((size_t)juce::jmax(1, layer.frames), 1.0f);
    lights.resize(levels.size());
}

const Fitted& Lamp::lightOf(int index, const juce::Image& background) {
    auto& l = lights[(size_t)index];
    if (l.image.isNull()) l = fit(lightAdded(layer.art(index), background, layer.rect.getPosition()), layer.rect.getPosition(), shownAt);
    return l;
}

const Fitted& Lamp::light(float level, const juce::Image& background, const juce::AffineTransform& toPixels) {
    if (toPixels != shownAt) {
        shownAt = toPixels;
        for (auto& l : lights) l = {};
    }
    // between the two brightnesses around it, by its logarithm, as the eye has it; under the
    // lowest, that one fading out
    const int above = (int)(std::lower_bound(levels.begin(), levels.end(), level) - levels.begin());
    if (above == (int)levels.size()) return lightOf(above - 1, background);
    const auto& upper = lightOf(above, background);
    if (upper.image.isNull()) return upper;
    const float to = levels[(size_t)above];
    if (above == 0) {
        mixed = {mix({}, upper.image, level / to), upper.at};
    } else {
        const float from = levels[(size_t)above - 1];
        mixed = {mix(lightOf(above - 1, background).image, upper.image, std::log(level / from) / std::log(to / from)), upper.at};
    }
    return mixed;
}

// Work in the release art's pixels (48 mm across a knob patch, 44 mm across a toggle).
// The photo already contains the controls at rest, including the switch's retaining ring.
juce::Image tapedControl(const juce::Image& background, juce::Rectangle<int> rect, const juce::Image& switchUp,
                         const juce::Image& bare) {
    if (rect.isEmpty() || background.isNull()) return {};
    juce::Image img(juce::Image::ARGB, rect.getWidth(), rect.getHeight(), true);
    juce::Graphics g(img);
    const bool toggle = switchUp.isValid();
    const float scale = (float)rect.getWidth() / (toggle ? 425.0f : 464.0f);
    const auto centre = rect.withZeroOrigin().toFloat().getCentre();
    const auto shaft = toggle ? centre.translated(-19.5f * scale, 6.0f * scale) : centre;
    const auto toImage = juce::AffineTransform::scale(scale).translated(shaft);

    if (toggle) {
        // Borrow only the lower lever area and unlit lower lamp from the up pose.
        // Feather each into the original panel so differences in lighting stay local.
        juce::Image mask(juce::Image::ARGB, rect.getWidth(), rect.getHeight(), true);
        {
            juce::Graphics m(mask);
            m.addTransform(toImage);
            const auto spot = [&](float x, float y, float inner, float outer) {
                juce::ColourGradient fade(juce::Colours::white, x, y, juce::Colours::transparentWhite,
                                          x + outer, y, true);
                fade.addColour(inner / outer, juce::Colours::white);
                m.setGradientFill(fade);
                m.fillEllipse(x - outer, y - outer, 2 * outer, 2 * outer);
            };
            spot(0, 49, 45, 70);
            spot(150, 67, 25, 50);
        }
        juce::Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(mask, {});
        g.drawImageAt(switchUp, 0, 0);
    }

    g.addTransform(toImage);
    if (!toggle) {
        // Blend back into the panel just inside the scale marks, unless the bare frame shows the
        // panel there already; then the hole the knob was on.
        const auto panel = bare.isValid()
                               ? bare.getPixelAt(rect.getWidth() / 2, rect.getHeight() / 2)
                               : background.getPixelAt(rect.getCentreX(), rect.getCentreY() - juce::roundToInt(137 * scale));
        if (bare.isNull()) {
            juce::ColourGradient blend(panel, 0, 0, panel.withAlpha(0.0f), 150, 0, true);
            blend.addColour(0.79, panel);
            g.setGradientFill(blend);
            g.fillEllipse(-150, -150, 300, 300);
        }
        g.setColour(panel.brighter(0.22f));
        g.fillEllipse(-67, -67, 134, 134);
        g.setColour(juce::Colour(0xff100f10));
        g.fillEllipse(-65, -65, 130, 130);
    }

    g.addTransform(juce::AffineTransform::rotation(toggle ? -0.084f : -0.065f));
    juce::Random random(rect.getX() + rect.getY());
    juce::Path strip;
    strip.startNewSubPath(-112, -61);
    for (int side : {1, -1})
        for (int i = -61; i <= 61; ++i)
            strip.lineTo((float)side * (110.0f + random.nextFloat() * 5.0f + 2.0f * std::sin((float)i * 0.1f)),
                         (float)(i * side));
    strip.closeSubPath();
    juce::DropShadow(juce::Colours::black.withAlpha(0.24f), 2, {0, 1}).drawForPath(g, strip);
    g.reduceClipRegion(strip);
    juce::Image paper(juce::Image::RGB, 234, 124, false);
    // Separate pen strokes with different pressure, slight bends and overlapping tips.
    // Vary the handwriting a little per control, keeping it stable across repaints.
    juce::Image ink(juce::Image::SingleChannel, paper.getWidth(), paper.getHeight(), true);
    {
        juce::Graphics pen(ink);
        pen.setColour(juce::Colours::white);
        pen.addTransform(juce::AffineTransform::rotation(0.03f + random.nextFloat() * 0.06f)
                             .translated(117, 62));
        const auto stroke = [&](float x, float y, float cx, float cy, float endX, float endY, float width) {
            juce::Path line;
            line.startNewSubPath(x, y);
            line.quadraticTo(cx, cy, endX, endY);
            pen.strokePath(line, juce::PathStrokeType(width, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        };
        const float lean = random.nextFloat() * 4.0f;
        stroke(-48, 19, -45, 4, -42 + lean, -17, 6.7f);
        stroke(-42 + lean, -17, -31, 5, -21, 17, 6.0f);
        stroke(-21, 17, -18, 1, -14 + lean, -22, 6.5f);
        stroke(-13, 30, -1, 0, 15 + lean, -32, 6.3f);
        stroke(11, 20, 19, -2, 31 + lean, -20, 6.6f);
        stroke(31 + lean, -20, 38 + lean, -12, 42, 18, 7.0f);
        stroke(12, 9, 26, 4, 45, 3, 5.4f);
    }
    // The paper dips into a knob hole and rises over the switch collar. Light from
    // the upper right catches opposite sides of those two circular edges.
    const float radius = toggle ? 76.0f : 65.0f;
    for (int x = 0; x < paper.getWidth(); ++x) {
        const int fibre = random.nextInt(13) - 6;
        for (int y = 0; y < paper.getHeight(); ++y) {
            const float dx = (float)x - 117.0f, dy = (float)y - 62.0f;
            const float distance = std::sqrt(dx * dx + dy * dy);
            const float edge = (distance - radius) / 6.0f;
            const float slope = (dx - dy) / radius * std::exp(-edge * edge);
            const int relief = juce::roundToInt((toggle ? 14.0f : -16.0f) * slope);
            const int grain = juce::jmin(37, fibre + random.nextInt(29) - 14 + (x - y) / 12 + relief);
            const auto kraft = juce::Colour::fromRGB((juce::uint8)(218 + grain), (juce::uint8)(194 + grain),
                                                     (juce::uint8)(150 + grain));
            const float coverage = ink.getPixelAt(x, y).getFloatAlpha();
            const float density = 0.82f + random.nextFloat() * 0.18f;
            paper.setPixelAt(x, y, kraft.interpolatedWith(juce::Colour(0xff211917), coverage * density));
        }
    }
    g.setOpacity(0.89f);
    g.drawImageAt(paper, -117, -62);
    return img;
}

}  // namespace ui
