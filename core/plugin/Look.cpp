#include "Look.h"

#include "Theme.h"

namespace ui {

// JUCE's defaults in our colours: anything not drawn below takes these.
Look::Look()
    : LookAndFeel_V4({kPanel, kInk, kRaised,  // window, widget and menu backgrounds
                      kLine, kText,           // outline, text
                      kAmber, kInk,           // the lit fill, text on it
                      kHover, kText}) {       // a highlighted row, menu text
    setColour(juce::PopupMenu::backgroundColourId, kRaised);
    setColour(juce::PopupMenu::textColourId, kText);
    setColour(juce::PopupMenu::headerTextColourId, kDim);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, kHover);
    setColour(juce::PopupMenu::highlightedTextColourId, kText);
    setColour(juce::TextButton::buttonColourId, kInk);
    setColour(juce::TextButton::buttonOnColourId, kAmber);
    setColour(juce::TextButton::textColourOffId, kText);
    setColour(juce::TextButton::textColourOnId, kInk);
    setColour(juce::ToggleButton::textColourId, kText);
    setColour(juce::ToggleButton::tickColourId, kAmber);
    setColour(juce::TextEditor::focusedOutlineColourId, kAmber);
    setColour(juce::TextEditor::highlightColourId, kAmber.withAlpha(0.35f));
    setColour(juce::TextEditor::highlightedTextColourId, kText);
    setColour(juce::CaretComponent::caretColourId, kAmber);
    setColour(juce::ComboBox::arrowColourId, kAmber);
    setColour(juce::ScrollBar::thumbColourId, kDim.withAlpha(0.5f));
}

// ---- text buttons

void Look::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool over,
                                bool down) {
    auto fill = background;
    if (down) fill = background == kInk ? kHover.darker(0.15f) : background.darker(0.12f);
    else if (over) fill = background == kInk ? kHover : background.brighter(0.12f);
    if (!button.isEnabled()) fill = fill.withMultipliedAlpha(0.35f);
    g.setColour(fill);
    g.fillRoundedRectangle(button.getLocalBounds().toFloat(), 4.0f);
}

juce::Font Look::getTextButtonFont(juce::TextButton& button, int) {
    return font(13.0f, button.getToggleState());  // the amber one bold
}

void Look::drawTickBox(juce::Graphics& g, juce::Component& c, float x, float y, float w, float h, bool ticked,
                       bool enabled, bool over, bool) {
    const auto box = juce::Rectangle<float>(x, y, w, h).reduced(0.5f);
    const float alpha = enabled ? 1.0f : 0.35f;
    g.setColour(kInk.withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour((over && enabled ? kDim : kLine).withMultipliedAlpha(alpha));
    g.drawRoundedRectangle(box, 4.0f, 1.0f);
    if (!ticked) return;
    const auto t = box.reduced(w * 0.25f);
    juce::Path tick;
    tick.startNewSubPath(t.getX(), t.getCentreY());
    tick.lineTo(t.getX() + t.getWidth() * 0.35f, t.getBottom());
    tick.lineTo(t.getRight(), t.getY());
    g.setColour(c.findColour(juce::ToggleButton::tickColourId).withMultipliedAlpha(alpha));
    g.strokePath(tick, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ---- callouts

void Look::drawCallOutBoxBackground(juce::CallOutBox& box, juce::Graphics& g, const juce::Path& path,
                                    juce::Image& cachedShadow) {
    if (cachedShadow.isNull()) {
        cachedShadow = {juce::Image::ARGB, box.getWidth(), box.getHeight(), true};
        juce::Graphics shadow(cachedShadow);
        juce::DropShadow(juce::Colours::black.withAlpha(0.5f), 16, {0, 6}).drawForPath(shadow, path);
    }
    g.setColour(juce::Colours::black);
    g.drawImageAt(cachedShadow, 0, 0);
    g.setColour(kPanel);
    g.fillPath(path);
    g.setColour(kLine);
    g.strokePath(path, juce::PathStrokeType(1.0f));
}

// ---- menus

juce::Font Look::getPopupMenuFont() { return font(15.0f, false); }

// Rows with room around the text (JUCE's own are 1.3 times the font).
void Look::getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardHeight, int& width,
                                     int& height) {
    LookAndFeel_V4::getIdealPopupMenuItemSize(text, isSeparator, standardHeight, width, height);
    height = isSeparator ? 9 : 28;
}

void Look::drawPopupMenuBackground(juce::Graphics& g, int width, int height) {
    g.fillAll(kRaised);
    g.setColour(kLine);
    g.drawRect(0, 0, width, height);
}

void Look::drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                      const juce::String& name) {
    g.setFont(font(11.0f, true, 0.14f));
    g.setColour(kDim);
    g.drawText(name.toUpperCase(), area.reduced(12, 0).withTrimmedTop(4), juce::Justification::centredLeft);
}

// The model tag (or why an action is off) on the right, dim; the preset playing ticked in amber.
void Look::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                             bool isHighlighted, bool isTicked, bool, const juce::String& text,
                             const juce::String& tag, const juce::Drawable*, const juce::Colour* textColour) {
    if (isSeparator) {
        g.setColour(kLine);
        g.fillRect(area.reduced(8, 0).withSizeKeepingCentre(area.getWidth() - 16, 1));
        return;
    }
    auto r = area.reduced(4, 1).toFloat();
    if (isHighlighted && isActive) {
        g.setColour(kHover);
        g.fillRoundedRectangle(r, 4.0f);
    }
    r.removeFromLeft(4.0f);
    const auto tickBox = r.removeFromLeft(18.0f).withSizeKeepingCentre(10.0f, 10.0f);
    if (isTicked) {
        juce::Path tick;
        tick.startNewSubPath(tickBox.getX(), tickBox.getCentreY());
        tick.lineTo(tickBox.getX() + 3.5f, tickBox.getBottom() - 1.0f);
        tick.lineTo(tickBox.getRight(), tickBox.getY() + 1.0f);
        g.setColour(kAmber);
        g.strokePath(tick, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    r.removeFromRight(8.0f);
    const bool isModel = tag == tag.toUpperCase();  // or a hint, in words
    const auto tagFont = isModel ? font(10.0f, true, 0.1f) : font(12.0f, false);
    const float tagW = tag.isEmpty() ? 0.0f : textWidth(tagFont, tag) + 2.0f;
    if (tag.isNotEmpty()) {
        g.setColour(kDim.withAlpha(isActive ? 1.0f : 0.7f));
        g.setFont(tagFont);
        g.drawText(tag, r.removeFromRight(tagW), juce::Justification::centredRight, false);
        r.removeFromRight(12.0f);
    }
    const auto colour = textColour != nullptr ? *textColour : kText;
    g.setColour(isActive ? colour : colour.withAlpha(0.35f));
    g.setFont(getPopupMenuFont());
    g.drawText(text, r, juce::Justification::centredLeft, true);
}

}  // namespace ui
