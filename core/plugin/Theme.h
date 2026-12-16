// The editors' look, shared by every lab's editor, its top bar and WahLab's settings and Guts panels:
// colours, type and how numbers read.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

inline const juce::Colour kAmber{0xffeaa03c};     // lit text and controls
inline const juce::Colour kText{0xffe9e4d8};      // plain text
inline const juce::Colour kDim{0xff8f8f94};       // secondary text
inline const juce::Colour kPanel{0xff222224};     // panel backgrounds
inline const juce::Colour kInk{0xff141415};       // buttons, boxes
inline const juce::Colour kBackdrop{0xff58585b};  // behind the artwork
inline const juce::Colour kScreen{0xff0b0a09};    // the display's dark glass
inline const juce::Colour kRed{0xffff5a3c};       // a meter at 0 dB
inline const juce::Colour kRaised{0xff222224};    // the top bar's menus and boxes (as kPanel)
inline const juce::Colour kHover{0xff2e2e31};     // a control under the mouse
inline const juce::Colour kLine{0xff3a3a3d};      // outlines, rules
inline const juce::Colour kBrass{0xffb08850};     // the preset window's dim amber
inline const juce::Colour kGlassEdge{0xff4a4238};  // the glass's outline (the preset window, notices)

// The panels' type: the platform's sans, `kerning` spreading capitals apart.
inline juce::Font font(float height, bool bold, float kerning = 0.0f) {
    const auto style = bold ? juce::Font::bold : juce::Font::plain;
    return juce::Font(juce::FontOptions(height, style).withKerningFactor(kerning));
}

inline juce::String hzText(double hz) {
    return hz >= 1000.0 ? juce::String(hz / 1000.0, 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz";
}

// A panel's dark glass, as the top bar's preset window: near-black, shadowed at the top, its edge.
inline void paintGlassPanel(juce::Graphics& g, juce::Rectangle<float> glass) {
    glass = glass.reduced(0.5f);
    g.setColour(kScreen);
    g.fillRoundedRectangle(glass, 6.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.8f), 0.0f, glass.getY(),
                                           juce::Colours::black.withAlpha(0.0f), 0.0f, glass.getY() + 8.0f, false));
    g.fillRoundedRectangle(glass, 6.0f);
    g.setColour(kGlassEdge);
    g.drawRoundedRectangle(glass, 6.0f, 1.0f);
}

// A text button in the panels' colours: dark, amber when on.
inline void styleButton(juce::TextButton& b) {
    b.setColour(juce::TextButton::buttonColourId, kInk);
    b.setColour(juce::TextButton::buttonOnColourId, kAmber);
    b.setColour(juce::TextButton::textColourOffId, kText);
    b.setColour(juce::TextButton::textColourOnId, kInk);
}

}  // namespace ui
