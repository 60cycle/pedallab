// The editors' look as JUCE draws it: the design system's tokens (Theme.h) in place of JUCE's own
// blue-grey scheme, so nothing JUCE draws by default (a button's outline, a callout's frame, a
// combo box's list) shows a colour that isn't ours. Controls take their colours from it, set only
// where one differs (a note's dim text: Theme.h dimLabel). The editor, the Guts window and the
// preset menu use it; the looks for the sliders and tooltips build on it.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

struct Look : juce::LookAndFeel_V4 {
    Look();

    // Text buttons: a fill, no outline (ink, hover under the mouse; amber for the one to press).
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool over,
                              bool down) override;
    juce::Font getTextButtonFont(juce::TextButton& button, int height) override;
    // Tick boxes: ink in a line outline (dim under the mouse), an amber tick.
    void drawTickBox(juce::Graphics& g, juce::Component& c, float x, float y, float w, float h, bool ticked,
                     bool enabled, bool over, bool down) override;

    // Callouts: the panel's grey to the edge, a dark line round it, a soft shadow under it.
    void drawCallOutBoxBackground(juce::CallOutBox& box, juce::Graphics& g, const juce::Path& path,
                                  juce::Image& cachedShadow) override;
    float getCallOutBoxCornerSize(const juce::CallOutBox&) override { return 8.0f; }

    // Menus: the preset list's, and any other (a combo box's list).
    juce::Font getPopupMenuFont() override;
    void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardHeight, int& width,
                                   int& height) override;
    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;
    void drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                    const juce::String& name) override;
    void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& tag, const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
};

}  // namespace ui
