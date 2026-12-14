#include "Screen.h"

#include "Theme.h"

namespace ui {

void glowText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> box, float height, bool bold,
              juce::Justification just, juce::Colour colour) {
    juce::GlyphArrangement ga;
    const juce::Font font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
    ga.addFittedText(font, text, box.getX(), box.getY(), box.getWidth(), box.getHeight(), just, 1, 0.6f);
    juce::Path path;
    ga.createPath(path);
    juce::DropShadow(colour.withAlpha(0.55f * colour.getFloatAlpha()), 10, {}).drawForPath(g, path);
    g.setColour(colour);
    g.fillPath(path);
}

void paintGlass(juce::Graphics& g, juce::Rectangle<float> glass, float corner, juce::Colour amber, bool hover) {
    g.setColour(kScreen);
    g.fillRoundedRectangle(glass, corner);
    g.setGradientFill(juce::ColourGradient(amber.withAlpha(hover ? 0.16f : 0.10f), glass.getCentreX(),
                                           glass.getBottom(), amber.withAlpha(0.0f), glass.getCentreX(),
                                           glass.getY() + glass.getHeight() * 0.25f, true));
    g.fillRoundedRectangle(glass, corner);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.7f), glass.getX(), glass.getY(),
                                           juce::Colours::black.withAlpha(0.0f), glass.getX(), glass.getY() + 14.0f,
                                           false));
    g.fillRoundedRectangle(glass, corner);
    g.setColour(hover ? amber.withAlpha(0.35f) : juce::Colours::white.withAlpha(0.06f));
    g.drawRoundedRectangle(glass.reduced(0.75f), corner, 1.5f);
}

void paintReflection(juce::Graphics& g, juce::Rectangle<float> glass, float corner) {
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.045f), glass.getX(), glass.getY(),
                                           juce::Colours::white.withAlpha(0.0f), glass.getX(), glass.getCentreY(),
                                           false));
    g.fillRoundedRectangle(glass.reduced(2.0f), juce::jmax(0.0f, corner - 2.0f));
}

void paintMeter(juce::Graphics& g, juce::Rectangle<float> box, const char* name, float db, juce::Colour amber,
                juce::Colour dim, int segments, float textHeight) {
    glowText(g, name, box.removeFromLeft(2.2f * textHeight), textHeight, true, juce::Justification::centredLeft, dim);
    glowText(g, db > -99.0f ? juce::String(juce::roundToInt(db)) : juce::String::fromUTF8("–"),
             box.removeFromRight(2.1f * textHeight), textHeight + 1.0f, false, juce::Justification::centredRight,
             db > -0.5f ? kRed : amber);
    const auto seg = box.reduced(4.0f, 0.0f).withSizeKeepingCentre(box.getWidth() - 8.0f, 9.0f);
    const float w = seg.getWidth() / (float)segments;
    const float lit = (db + 60.0f) / 60.0f * (float)segments;
    for (int i = 0; i < segments; ++i) {
        const auto cell = juce::Rectangle<float>(seg.getX() + w * (float)i, seg.getY(), w - 2.0f, seg.getHeight());
        const bool on = (float)i < lit;
        const auto c = i >= segments - 1 ? kRed : amber;  // the last cell: 0 dB
        g.setColour(on ? c : c.withAlpha(0.10f));
        g.fillRoundedRectangle(cell, 1.5f);
    }
}

void paintSlider(juce::Graphics& g, juce::Rectangle<float> row, float nameWidth, const juce::String& name,
                 float position, bool active, juce::Colour amber, juce::Colour dim) {
    glowText(g, name, row.removeFromLeft(nameWidth), 21.0f, true, juce::Justification::centredLeft,
             active ? amber : dim);
    const float v = juce::jlimit(0.0f, 1.0f, position);
    glowText(g, juce::String(juce::roundToInt(v * 100.0f)) + " %", row.removeFromRight(64.0f), 21.0f, false,
             juce::Justification::centredRight, amber);
    const auto track = row.reduced(8.0f, 0.0f);
    const float y = track.getCentreY(), x = track.getX() + track.getWidth() * v;
    g.setColour(amber.withAlpha(0.3f));
    g.fillRoundedRectangle(track.getX(), y - 1.5f, track.getWidth(), 3.0f, 1.5f);
    g.setColour(amber.withAlpha(0.7f));
    g.fillRoundedRectangle(track.getX(), y - 1.5f, x - track.getX(), 3.0f, 1.5f);
    g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f), x, y, amber.withAlpha(0.0f), x + 14.0f, y, true));
    g.fillEllipse(juce::Rectangle<float>(28.0f, 28.0f).withCentre({x, y}));
    g.setColour(amber.brighter(active ? 0.6f : 0.4f));
    g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, y}));
}

void paintSweep(juce::Graphics& g, juce::Rectangle<float> row, float nameWidth, const juce::String& name,
                float position, const juce::String& value, juce::Colour amber, juce::Colour dim) {
    glowText(g, name, row.removeFromLeft(nameWidth), 25.0f, true, juce::Justification::centredLeft, dim);
    glowText(g, value, row.removeFromRight(86.0f), 25.0f, false, juce::Justification::centredRight, amber);
    const auto track = row.reduced(8.0f, 0.0f);
    const float y = track.getCentreY(), x = track.getX() + track.getWidth() * juce::jlimit(0.0f, 1.0f, position);
    g.setColour(amber.withAlpha(0.3f));
    g.fillRoundedRectangle(track.getX(), y - 1.5f, track.getWidth(), 3.0f, 1.5f);
    g.setGradientFill(juce::ColourGradient(amber.withAlpha(0.45f), x, y, amber.withAlpha(0.0f), x + 14.0f, y, true));
    g.fillEllipse(juce::Rectangle<float>(28.0f, 28.0f).withCentre({x, y}));
    g.setColour(amber.brighter(0.4f));
    g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({x, y}));
}

juce::Rectangle<float> gearArea() { return {kLayoutWidth - 106.0f, 26.0f, 80.0f, 80.0f}; }

void paintGear(juce::Graphics& g, juce::Rectangle<float> disc, bool hover) {
    const auto r = disc.reduced(14.0f);
    const auto c = r.getCentre();
    juce::Path gear;
    const int teeth = 8;
    const float ro = r.getWidth() * 0.46f, ri = ro * 0.74f;
    for (int i = 0; i < teeth * 2; ++i) {
        const float a0 = juce::MathConstants<float>::twoPi * (float)i / (float)(teeth * 2);
        const float a1 = juce::MathConstants<float>::twoPi * (float)(i + 1) / (float)(teeth * 2);
        const float rad = (i % 2 == 0) ? ro : ri;
        const auto p0 = c.getPointOnCircumference(rad, a0), p1 = c.getPointOnCircumference(rad, a1);
        if (i == 0) gear.startNewSubPath(p0);
        else gear.lineTo(p0);
        gear.lineTo(p1);
    }
    gear.closeSubPath();
    gear.addEllipse(juce::Rectangle<float>(ro * 0.8f, ro * 0.8f).withCentre(c));
    gear.setUsingNonZeroWinding(false);

    // Dark badge so the gear reads against the busy wood floor.
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(disc.translated(0.0f, 3.0f));
    g.setColour(kInk.withAlpha(0.85f));
    g.fillEllipse(disc);
    g.setColour(hover ? kAmber.withAlpha(0.85f) : juce::Colours::white.withAlpha(0.12f));
    g.drawEllipse(disc.reduced(0.75f), 1.5f);

    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillPath(gear, juce::AffineTransform::translation(0.0f, 2.0f));
    g.setColour(hover ? kAmber.brighter(0.15f) : kText);
    g.fillPath(gear);
}

}  // namespace ui
