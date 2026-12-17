#include "TopBar.h"

#include <cmath>

#include "DevBuild.h"
#include "Dialogs.h"
#include "Icons.h"
#include "Screen.h"
#include "Theme.h"

namespace ui {

namespace {
const juce::Colour kBlindOn{0xff3a2c17};
}  // namespace

TopBar::TopBar(LabProcessor& l, BlindTest& b) : lab(l), presets(l.presets()), slots(presets.slots()), blind(b) {
    presets.rescan();  // another instance may have saved one
    refreshNow();
}

// The preset list draws with `look`: it closes first.
TopBar::~TopBar() {
    if (menuOpen) juce::PopupMenu::dismissAllActiveMenus();
}

// Centred, up to 440 wide, between the left group (to 227) and the gear (or the tags left of it),
// 16 clear of each.
juce::Rectangle<float> TopBar::glassArea() const {
    const float wide = (float)getWidth(), from = 243.0f, to = updateTag().getX() - 16.0f;
    const float w = juce::jlimit(120.0f, 440.0f, to - from);
    return {juce::jlimit(from, juce::jmax(from, to - w), (wide - w) / 2.0f), 6.0f, w, 38.0f};
}

juce::Rectangle<float> TopBar::area(Hit h) const {
    const auto glass = glassArea();
    switch (h) {
        case Hit::slotA: return {17, 12, 38, 28};
        case Hit::slotB: return {58, 12, 38, 28};
        case Hit::copy: return {107, 8, 76, 36};
        case Hit::blind: return {191, 8, 36, 36};
        case Hit::prev: return glass.withWidth(32.0f);
        case Hit::name: return glass.reduced(32.0f, 0.0f);
        case Hit::next: return glass.withTrimmedLeft(glass.getWidth() - 32.0f);
        case Hit::update: return updateTag();
        case Hit::gear: return {(float)getWidth() - 52.0f, 6, 40, 40};
        case Hit::none: break;
    }
    return {};
}

// A Dev build's tag, left of the gear; none in a release (from where the gear starts).
juce::Rectangle<float> TopBar::devTag() const {
    const float gear = (float)getWidth() - 52.0f;
    const float w = build::kDev ? 36.0f : 0.0f;
    return {gear - (build::kDev ? 40.0f : 0.0f), 16.0f, w, 20.0f};
}

// Left of DEV, or of the gear; none while there is no newer release (from where those start).
juce::Rectangle<float> TopBar::updateTag() const {
    const float right = devTag().getX() - (build::kDev ? 6.0f : 4.0f);
    if (!shownUpdate) return {devTag().getX(), 16.0f, 0.0f, 20.0f};
    const float w = std::ceil(textWidth(font(10.0f, true, 0.12f), updates->latest() + " OUT")) + 16.0f;
    return {right - w, 16.0f, w, 20.0f};
}

juce::Rectangle<int> TopBar::gearBounds() const { return area(Hit::gear).toNearestInt(); }

TopBar::Hit TopBar::hitAt(juce::Point<float> p) const {
    for (auto h :
         {Hit::slotA, Hit::slotB, Hit::copy, Hit::blind, Hit::prev, Hit::name, Hit::next, Hit::update, Hit::gear})
        if (area(h).contains(p)) return h;
    return Hit::none;
}

// While blind, nothing that would tell the slots apart.
bool TopBar::enabled(Hit h) const {
    if (h == Hit::none) return false;
    return !blind.on || (h != Hit::copy && h != Hit::prev && h != Hit::name && h != Hit::next);
}

void TopBar::update() {
    if (++frame % 3 == 0) refreshNow();  // comparing with the preset, ten times a second
}

void TopBar::refreshNow() {
    const int a = slots.active();
    const auto s = slots.slot(a);
    if (a != shownActive || s.name != shown.name || s.user != shown.user || s.model != shown.model ||
        s.edited != shown.edited || blind.on != shownBlind || blind.slots != shownXY ||
        (updates->state() == UpdateCheck::State::available) != shownUpdate) {
        shownUpdate = updates->state() == UpdateCheck::State::available;
        shown = s;
        shownActive = a;
        shownBlind = blind.on;
        shownXY = blind.slots;
        repaint();
    }
}

void TopBar::mouseMove(const juce::MouseEvent& e) {
    const auto h = hitAt(e.position);
    if (h != hover) {
        hover = h;
        setMouseCursor(enabled(h) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void TopBar::mouseExit(const juce::MouseEvent&) {
    hover = Hit::none;
    repaint();
}

void TopBar::mouseUp(const juce::MouseEvent& e) {
    const auto h = hitAt(e.position);
    if (e.mouseWasClicked() && enabled(h)) click(h);
}

// Over the preset window: wheel up for the previous preset, one per notch.
void TopBar::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    const auto h = hitAt(e.position);
    if (!enabled(h) || (h != Hit::prev && h != Hit::name && h != Hit::next)) return;
    if (const int by = wheelSteps.take(wheel)) {
        step(by);
        refreshNow();
    }
}

void TopBar::click(Hit h) {
    switch (h) {
        case Hit::slotA:
        case Hit::slotB: {
            const int i = h == Hit::slotA ? 0 : 1;
            slots.select(blind.on ? blind.slotFor(i) : i);
            if (blind.on && onBlind) onBlind();
            break;
        }
        case Hit::copy: confirmCopy(); break;
        case Hit::blind: toggleBlind(); break;
        case Hit::prev: step(-1); break;
        case Hit::next: step(1); break;
        case Hit::name:
            // The click that closed the list (outside it, on the window) lands here too: closed it stays.
            if (juce::Time::getMillisecondCounter() - menuClosedAt > 400) showMenu();
            break;
        case Hit::update:
        case Hit::gear:
            if (onSettings) onSettings();
            break;
        case Hit::none: break;
    }
    refreshNow();
    repaint();
}

void TopBar::confirmCopy() {
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    const int from = slots.active();
    auto copy = [safe = SafePointer<TopBar>(this), from] {
        if (safe == nullptr || safe->slots.active() != from || safe->blind.on) return;  // changed meanwhile
        safe->slots.copyToOther();
        if (safe->notify) safe->notify("Copied " + AbSlots::letter(from) + " to " + AbSlots::letter(1 - from));
        safe->repaint();
    };
    const auto button = area(Hit::copy).toNearestInt() + getPosition();
    juce::CallOutBox::launchAsynchronously(std::make_unique<ConfirmCopy>(from, copy), button, parent);
}

void TopBar::toggleBlind() {
    if (blind.on) blind.on = false;
    else blind.start();
    if (onBlind) onBlind();
    repaint();
}

void TopBar::step(int by) {
    const auto& list = presets.list();
    const int n = (int)list.size();
    if (n == 0) return;
    const auto s = slots.slot(slots.active());
    const int i = presets.indexOf(s.name, s.user);
    presets.load(list[(size_t)(i < 0 ? (by > 0 ? 0 : n - 1) : (i + by + n) % n)]);
}

juce::String TopBar::getTooltip() {
    switch (hover) {
        case Hit::slotA:
        case Hit::slotB:
            return blind.on ? "Blind slots: X and Y are your A and B in a random order. Click one to listen to it."
                            : "Compare: A and B are two settings to flip between with one click; what you change "
                              "stays in its slot, saved with the project. The models are level-matched, so the "
                              "comparison is fair.";
        case Hit::copy: {
            if (blind.on) return "Copy: off while blind.";
            const int a = slots.active();
            return "Copy: puts " + AbSlots::letter(a) + ", the slot playing, into " + AbSlots::letter(1 - a) +
                   ", to change one of them from the same start. Asks first.";
        }
        case Hit::blind:
            return "Blind mode: hides which of A and B plays, and the pedal with it, to choose between them by ear.";
        case Hit::prev:
        case Hit::name:
        case Hit::next: break;  // the preset window explains itself
        case Hit::update:
            return "PedalLab " + updates->latest() + " is out: click for the settings, with its Download.";
        case Hit::gear: return settingsTip;
        case Hit::none: break;
    }
    return {};
}

// ---- painting, in bar units

void TopBar::paint(juce::Graphics& g) {
    g.fillAll(kInk);
    g.setColour(juce::Colours::black);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
    paintSlots(g);
    paintCopy(g);
    paintBlind(g);
    paintWindow(g);
    paintDev(g);
    paintUpdate(g);
    paintGear(g);
}

void TopBar::paintSlots(juce::Graphics& g) const {
    g.setColour(kLine);
    g.drawRoundedRectangle(juce::Rectangle<float>(14, 9, 85, 34).reduced(0.5f), 7.0f, 1.0f);
    for (int i = 0; i < 2; ++i) {
        const auto h = i == 0 ? Hit::slotA : Hit::slotB;
        const auto r = area(h);
        const bool playing = slots.active() == (blind.on ? blind.slotFor(i) : i);
        if (playing || hover == h) {
            g.setColour(playing ? kAmber : kHover);
            g.fillRoundedRectangle(r, 4.0f);
        }
        g.setColour(playing ? kInk : kText);
        g.setFont(font(13.0f, true));
        g.drawText(blind.on ? (i == 0 ? "X" : "Y") : AbSlots::letter(i), r, juce::Justification::centred);
    }
}

void TopBar::paintCopy(juce::Graphics& g) const {
    const auto r = area(Hit::copy);
    const bool on = enabled(Hit::copy);
    g.setColour(on && hover == Hit::copy ? kDim : kLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    const auto c = on ? kText : kText.withAlpha(0.3f);
    g.setColour(c);
    icons::stroke(g, icons::copy(), {r.getX() + 10.0f, r.getCentreY() - 7.0f, 14.0f, 14.0f});
    const int a = blind.on ? 0 : slots.active();  // blind: not telling which plays
    g.setFont(font(12.0f, true));
    auto letter = [&](float x) { return juce::Rectangle<float>(r.getX() + x, r.getY(), 12.0f, r.getHeight()); };
    g.drawText(AbSlots::letter(a), letter(29.0f), juce::Justification::centred);
    icons::stroke(g, icons::arrow(), {r.getX() + 42.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f});
    g.drawText(AbSlots::letter(1 - a), letter(55.0f), juce::Justification::centred);
}

void TopBar::paintBlind(juce::Graphics& g) const {
    const auto r = area(Hit::blind);
    if (blind.on) {
        g.setColour(kBlindOn);
        g.fillRoundedRectangle(r, 6.0f);
    }
    g.setColour(blind.on ? kAmber : hover == Hit::blind ? kDim : kLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    g.setColour(blind.on ? kAmber : hover == Hit::blind ? kText : kDim);
    icons::stroke(g, icons::eyeOff(), r.withSizeKeepingCentre(16.0f, 16.0f));
}

void TopBar::paintWindow(juce::Graphics& g) const {
    const auto glass = glassArea();
    paintGlassPanel(g, glass);
    g.setColour(menuOpen ? kAmber : hover == Hit::name ? kAmber.withAlpha(0.6f) : kGlassEdge);
    g.drawRoundedRectangle(glass.reduced(0.5f), 6.0f, 1.0f);

    for (auto h : {Hit::prev, Hit::next}) {
        const auto b = area(h).withSizeKeepingCentre(10.0f, 10.0f);
        juce::Path tri;
        const float back = h == Hit::prev ? 7.0f : 3.0f, tip = h == Hit::prev ? 2.0f : 8.0f;  // x in its 10
        tri.addTriangle(b.getX() + back, b.getY() + 1.0f, b.getX() + back, b.getY() + 9.0f, b.getX() + tip,
                        b.getY() + 5.0f);
        g.setColour(!enabled(h) ? kGlassEdge : hover == h ? kAmber : kBrass);
        g.fillPath(tri);
    }

    auto r = area(Hit::name).reduced(6.0f, 0.0f);
    if (blind.on) {
        g.setColour(kBrass);
        g.setFont(font(13.0f, true, 0.14f));
        g.drawText("PRESET HIDDEN", r, juce::Justification::centredLeft);
        return;
    }
    const auto modelFont = font(11.0f, true, 0.12f);
    const auto model = lab.modelName(shown.model).toUpperCase();
    const float modelW = textWidth(modelFont, model) + 2.0f;
    g.setColour(kBrass);
    g.setFont(modelFont);
    g.drawText(model, r.removeFromRight(modelW), juce::Justification::centredRight);
    if (shown.name.isNotEmpty() && shown.edited) {
        r.removeFromRight(10.0f);
        paintEdited(g, r);
    }
    r.removeFromRight(10.0f);
    if (shown.name.isEmpty()) {
        g.setColour(kBrass.withAlpha(0.7f));
        g.setFont(font(13.0f, true, 0.14f));
        g.drawText("NO PRESET", r, juce::Justification::centredLeft);
    } else {
        glowText(g, shown.name.toUpperCase(), r, 15.0f, true, juce::Justification::centredLeft, kAmber);
    }
}

// DEV, so a Dev build's window is told from the release's.
void TopBar::paintDev(juce::Graphics& g) const {
    if (!build::kDev) return;
    const auto r = devTag();
    g.setColour(kGlassEdge);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    g.setColour(kBrass);
    g.setFont(font(10.0f, true, 0.12f));
    g.drawText("DEV", r, juce::Justification::centred);
}

// A newer release: lit amber, filled while hovered.
void TopBar::paintUpdate(juce::Graphics& g) const {
    if (!shownUpdate) return;
    const auto r = updateTag();
    if (hover == Hit::update) {
        g.setColour(kBlindOn);
        g.fillRoundedRectangle(r, 4.0f);
    }
    g.setColour(kAmber);
    g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    g.setFont(font(10.0f, true, 0.12f));
    g.drawText(updates->latest() + " OUT", r, juce::Justification::centred);
}

void TopBar::paintGear(juce::Graphics& g) const {
    g.setColour(hover == Hit::gear ? kAmber : kText);
    g.fillPath(icons::gear(area(Hit::gear).reduced(10.0f)));
}

}  // namespace ui
