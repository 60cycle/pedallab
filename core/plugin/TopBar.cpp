#include "TopBar.h"

#include <utility>

#include "Screen.h"
#include "Theme.h"

namespace ui {

namespace {
enum MenuId { kList = 10000, kSave, kSaveAs, kRename, kDelete, kImport, kExportOne, kExportAll };
constexpr int kListRows = 15;  // the preset list's rows before it scrolls
const juce::Colour kGlassEdge{0xff4a4238}, kBlindOn{0xff3a2c17};

// The icons, drawn in a 16-unit square placed on `box`.
juce::AffineTransform place(juce::Rectangle<float> box) {
    return juce::AffineTransform::scale(box.getWidth() / 16.0f).translated(box.getX(), box.getY());
}

juce::Path copyIcon() {
    juce::Path p;
    p.addRoundedRectangle(5.5f, 5.5f, 8.0f, 8.0f, 1.5f);
    p.startNewSubPath(2.5f, 10.5f);
    p.lineTo(2.5f, 2.5f);
    p.lineTo(10.5f, 2.5f);
    return p;
}

juce::Path arrowIcon() {
    juce::Path p;
    p.startNewSubPath(2.5f, 8.0f);
    p.lineTo(13.5f, 8.0f);
    p.startNewSubPath(9.5f, 4.0f);
    p.lineTo(13.5f, 8.0f);
    p.lineTo(9.5f, 12.0f);
    return p;
}

juce::Path eyeOffIcon() {
    juce::Path p;
    p.startNewSubPath(1.5f, 8.0f);
    p.cubicTo(3.5f, 4.6f, 5.8f, 3.5f, 8.0f, 3.5f);
    p.cubicTo(10.2f, 3.5f, 12.5f, 4.6f, 14.5f, 8.0f);
    p.cubicTo(12.5f, 11.4f, 10.2f, 12.5f, 8.0f, 12.5f);
    p.cubicTo(5.8f, 12.5f, 3.5f, 11.4f, 1.5f, 8.0f);
    p.closeSubPath();
    p.addEllipse(6.0f, 6.0f, 4.0f, 4.0f);
    p.startNewSubPath(2.5f, 2.5f);
    p.lineTo(13.5f, 13.5f);
    return p;
}

juce::Path gearIcon(juce::Rectangle<float> r) {
    const auto c = r.getCentre();
    const float ro = r.getWidth() * 0.5f, ri = ro * 0.74f;
    constexpr int kTeeth = 8;
    juce::Path gear;
    for (int i = 0; i < kTeeth * 2; ++i) {
        const float a0 = juce::MathConstants<float>::twoPi * (float)i / (float)(kTeeth * 2);
        const float a1 = juce::MathConstants<float>::twoPi * (float)(i + 1) / (float)(kTeeth * 2);
        const float rad = i % 2 == 0 ? ro : ri;
        const auto p0 = c.getPointOnCircumference(rad, a0), p1 = c.getPointOnCircumference(rad, a1);
        if (i == 0) gear.startNewSubPath(p0);
        else gear.lineTo(p0);
        gear.lineTo(p1);
    }
    gear.closeSubPath();
    gear.addEllipse(juce::Rectangle<float>(ro * 0.8f, ro * 0.8f).withCentre(c));
    gear.setUsingNonZeroWinding(false);
    return gear;
}

void stroke(juce::Graphics& g, const juce::Path& icon, juce::Rectangle<float> box) {
    g.strokePath(icon, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 place(box));
}

juce::String slotName(int slot) { return slot == 0 ? "A" : "B"; }
}  // namespace

// ---- the preset list's look

MenuLook::MenuLook() {
    setColour(juce::PopupMenu::backgroundColourId, kRaised);
    setColour(juce::PopupMenu::textColourId, kText);
    setColour(juce::PopupMenu::headerTextColourId, kDim);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, kHover);
    setColour(juce::PopupMenu::highlightedTextColourId, kText);
}

juce::Font MenuLook::getPopupMenuFont() { return font(14.0f, false); }

void MenuLook::drawPopupMenuBackground(juce::Graphics& g, int width, int height) {
    g.fillAll(kRaised);
    g.setColour(kLine);
    g.drawRect(0, 0, width, height);
}

void MenuLook::drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                          const juce::String& name) {
    g.setFont(font(11.0f, true, 0.14f));
    g.setColour(kDim);
    g.drawText(name.toUpperCase(), area.reduced(12, 0).withTrimmedTop(4), juce::Justification::centredLeft);
}

// The model tag (or why an action is off) on the right, dim; the preset playing ticked in amber.
void MenuLook::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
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
    const float tagW = tag.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth(tagFont, tag) + 2.0f;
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

// The presets in the menu, factory then yours: at most kListRows rows tall, scrolling past that,
// so the actions under it stay in view however many presets there are. Opens with the one
// playing in view.
class PresetList final : public juce::PopupMenu::CustomComponent {
public:
    struct Row {
        juce::String text, tag;
        int preset = -1;  // in Presets::list(); -1 for a section's header
        bool ticked = false;
    };

    PresetList(MenuLook& l, std::vector<Row> r, std::function<void(int)> chosen)
        : CustomComponent(false), look(l), rows(std::move(r)), onChosen(std::move(chosen)), content(*this) {
        int w = 0;
        look.getIdealPopupMenuItemSize("Ag", false, -1, w, rowH);
        view.setViewedComponent(&content, false);
        view.setScrollBarsShown(true, false);
        view.setScrollBarThickness(8);
        view.getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId, kDim.withAlpha(0.5f));
        addAndMakeVisible(view);
    }

    void getIdealSize(int& width, int& height) override {
        const auto textFont = look.getPopupMenuFont();
        float widest = 0.0f;
        for (const auto& r : rows) {
            const auto tagFont = r.tag == r.tag.toUpperCase() ? font(10.0f, true, 0.1f) : font(12.0f, false);
            widest = juce::jmax(widest, juce::GlyphArrangement::getStringWidth(textFont, r.text) +
                                            juce::GlyphArrangement::getStringWidth(tagFont, r.tag));
        }
        const bool scrolls = (int)rows.size() > kListRows;
        width = juce::roundToInt(widest) + 56 + (scrolls ? 10 : 0);  // drawPopupMenuItem's margins
        height = rowH * juce::jmin((int)rows.size(), kListRows);
    }

    void resized() override {
        view.setBounds(getLocalBounds());
        const int total = rowH * (int)rows.size();
        content.setSize(getWidth(), total);
        content.setSize(view.getMaximumVisibleWidth(), total);
        if (std::exchange(placed, true)) return;
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].ticked) view.setViewPosition(0, juce::jmax(0, (int)i * rowH - (getHeight() - rowH) / 2));
    }

private:
    struct Content : juce::Component {
        explicit Content(PresetList& l) : list(l) {}
        int rowAt(juce::Point<float> p) const {
            const int i = (int)p.y / list.rowH;
            return i >= 0 && i < (int)list.rows.size() && list.rows[(size_t)i].preset >= 0 ? i : -1;
        }
        void paint(juce::Graphics& g) override {
            const auto clip = g.getClipBounds();
            const int n = (int)list.rows.size();
            for (int i = clip.getY() / list.rowH; i < n && i * list.rowH < clip.getBottom(); ++i) {
                const auto& r = list.rows[(size_t)i];
                const juce::Rectangle<int> area(0, i * list.rowH, getWidth(), list.rowH);
                if (r.preset < 0) list.look.drawPopupMenuSectionHeader(g, area, r.text);
                else
                    list.look.drawPopupMenuItem(g, area, false, true, i == hover, r.ticked, false, r.text, r.tag,
                                                nullptr, r.ticked ? &kAmber : nullptr);
            }
        }
        void mouseMove(const juce::MouseEvent& e) override { setHover(rowAt(e.position)); }
        void mouseExit(const juce::MouseEvent&) override { setHover(-1); }
        void mouseUp(const juce::MouseEvent& e) override {
            const int i = rowAt(e.position);
            if (!e.mouseWasClicked() || i < 0) return;
            if (list.onChosen) list.onChosen(list.rows[(size_t)i].preset);
            list.triggerMenuItem();
        }
        void setHover(int i) {
            if (i == hover) return;
            hover = i;
            repaint();
        }
        PresetList& list;
        int hover = -1;
    };

    MenuLook& look;
    std::vector<Row> rows;
    std::function<void(int)> onChosen;
    int rowH = 24;
    bool placed = false;
    juce::Viewport view;
    Content content;
};

// Asks before the slot playing replaces the other, under the copy button.
class ConfirmCopy final : public juce::Component {
public:
    ConfirmCopy(int from, std::function<void()> copy) : onCopy(std::move(copy)) {
        const auto a = slotName(from), b = slotName(1 - from);
        title.setText("Copy " + a + " to " + b + "?", juce::dontSendNotification);
        title.setFont(font(14.0f, true));
        title.setColour(juce::Label::textColourId, kText);
        text.setText(b + "'s settings are replaced by " + a + "'s.", juce::dontSendNotification);
        text.setFont(font(13.0f, false));
        text.setColour(juce::Label::textColourId, kDim);
        styleButton(cancel);
        styleButton(ok);
        ok.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
        cancel.onClick = [this] { close(); };
        ok.onClick = [this] {
            const auto run = onCopy;
            close();
            if (run) run();
        };
        for (auto* c : std::initializer_list<juce::Component*>{&title, &text, &cancel, &ok}) addAndMakeVisible(c);
        setSize(300, 112);
    }
    void paint(juce::Graphics& g) override { g.fillAll(kPanel); }
    void resized() override {
        auto r = getLocalBounds().reduced(16, 14);
        title.setBounds(r.removeFromTop(20));
        r.removeFromTop(2);
        text.setBounds(r.removeFromTop(20));
        auto buttons = r.removeFromBottom(30);
        ok.setBounds(buttons.removeFromRight(84));
        buttons.removeFromRight(8);
        cancel.setBounds(buttons.removeFromRight(84));
    }

private:
    void close() {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    std::function<void()> onCopy;
    juce::Label title, text;
    juce::TextButton cancel{"Cancel"}, ok{"Copy"};
};

// ---- the bar

TopBar::TopBar(LabProcessor& l, BlindTest& b) : lab(l), presets(l.presets()), blind(b) {
    presets.rescan();  // another instance may have saved one
    update();
}

// The preset list draws with `look`: it closes first.
TopBar::~TopBar() {
    if (menuOpen) juce::PopupMenu::dismissAllActiveMenus();
}

void TopBar::setScale(float s) {
    barScale = s;
    repaint();
}

// Centred, up to 440 wide, between the left group (to 227) and the gear, 16 clear of each.
juce::Rectangle<float> TopBar::glassArea() const {
    const float wide = (float)getWidth() / barScale, from = 243.0f, to = wide - 68.0f;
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
        case Hit::gear: return {(float)getWidth() / barScale - 52.0f, 6, 40, 40};
        case Hit::none: break;
    }
    return {};
}

juce::Rectangle<int> TopBar::gearBounds() const { return (area(Hit::gear) * scale()).toNearestInt(); }

TopBar::Hit TopBar::hitAt(juce::Point<float> p) const {
    const auto q = p / scale();
    for (auto h : {Hit::slotA, Hit::slotB, Hit::copy, Hit::blind, Hit::prev, Hit::name, Hit::next, Hit::gear})
        if (area(h).contains(q)) return h;
    return Hit::none;
}

// While blind, nothing that would tell the slots apart.
bool TopBar::enabled(Hit h) const {
    if (h == Hit::none) return false;
    return !blind.on || (h != Hit::copy && h != Hit::prev && h != Hit::name && h != Hit::next);
}

void TopBar::update() {
    if (++frame % 3 != 0) return;  // comparing with the preset, ten times a second
    const int a = presets.active();
    const auto s = presets.slot(a);
    if (a != shownActive || s.name != shown.name || s.user != shown.user || s.model != shown.model ||
        s.edited != shown.edited || blind.on != shownBlind || blind.slots != shownXY) {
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
    const float dy = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    if (juce::exactlyEqual(dy, 0.0f)) return;
    if (wheel.isSmooth) {
        if ((dy > 0.0f) != (wheelAccum > 0.0f)) wheelAccum = 0.0f;  // direction changed
        wheelAccum += dy;
        constexpr float stepSize = 0.25f;
        if (std::abs(wheelAccum) < stepSize) return;
    }
    step((wheel.isSmooth ? wheelAccum : dy) > 0.0f ? -1 : 1);
    wheelAccum = 0.0f;
    frame = 2;
    update();
}

void TopBar::click(Hit h) {
    switch (h) {
        case Hit::slotA:
        case Hit::slotB: {
            const int i = h == Hit::slotA ? 0 : 1;
            presets.select(blind.on ? blind.slotFor(i) : i);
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
        case Hit::gear:
            if (onSettings) onSettings();
            break;
        case Hit::none: break;
    }
    frame = 2;  // shows it now
    update();
    repaint();
}

void TopBar::confirmCopy() {
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    const int from = presets.active();
    auto copy = [safe = SafePointer<TopBar>(this), from] {
        if (safe == nullptr || safe->presets.active() != from || safe->blind.on) return;  // changed meanwhile
        safe->presets.copyToOther();
        if (safe->notify) safe->notify("Copied " + slotName(from) + " to " + slotName(1 - from));
        safe->repaint();
    };
    const auto button = (area(Hit::copy) * scale()).toNearestInt() + getPosition();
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
    const auto s = presets.slot(presets.active());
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
            const int a = presets.active();
            return "Copy: puts " + slotName(a) + ", the slot playing, into " + slotName(1 - a) +
                   ", to change one of them from the same start. Asks first.";
        }
        case Hit::blind:
            return "Blind mode: hides which of A and B plays, and the pedal with it, to choose between them by ear.";
        case Hit::prev: return "Previous preset.";
        case Hit::next: return "Next preset.";
        case Hit::name:
            return "Presets: the factory's and yours. EDITED: changed since it was loaded. Click for the list, to "
                   "save, import or export, or scroll to step through them.";
        case Hit::gear: return settingsTip;
        case Hit::none: break;
    }
    return {};
}

// ---- the menu

void TopBar::showMenu(juce::Component* parent) {
    presets.rescan();
    const auto s = presets.slot(presets.active());
    const auto& list = presets.list();
    std::vector<PresetList::Row> rows{{"Factory", {}}};
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& p = list[i];
        if (p.user && (i == 0 || !list[i - 1].user)) rows.push_back({"Yours", {}});
        const auto model = presets.modelName(p.sound.getProperty("model")).toUpperCase();
        rows.push_back({p.name, model, (int)i, p.name == s.name && p.user == s.user});
    }
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    listChoice = -1;
    auto chosen = [safe = SafePointer<TopBar>(this)](int i) {
        if (safe != nullptr) safe->listChoice = i;
    };
    menu.addCustomItem(kList, std::make_unique<PresetList>(look, std::move(rows), chosen));
    auto action = [&menu](int id, const juce::String& text, const juce::String& hint, bool enabled) {
        juce::PopupMenu::Item item(text);
        item.itemID = id;
        item.isEnabled = enabled;
        item.shortcutKeyDescription = hint;
        menu.addItem(item);
    };
    const bool mine = s.user && presets.find(s.name, true) != nullptr;
    const juce::String saveHint = mine ? (s.edited ? juce::String() : "No changes")
                                  : s.name.isEmpty() ? "Save as new instead"
                                  : s.user           ? "Deleted: save as new"
                                                     : "Factory presets stay as they are";
    menu.addSeparator();
    action(kSave, "Save", saveHint, presets.canSave());
    action(kSaveAs, "Save as new", {}, true);
    action(kRename, "Rename", {}, mine);
    action(kDelete, "Delete", {}, mine);
    menu.addSeparator();
    int numYours = 0;
    for (const auto& p : list) numYours += p.user ? 1 : 0;
    action(kImport, "Import presets", "From a file", true);
    action(kExportOne, "Export this preset", {}, true);
    const auto count = juce::String(numYours) + (numYours == 1 ? " preset" : " presets");
    action(kExportAll, "Export all yours", numYours == 0 ? juce::String("None saved yet") : count, numYours > 0);

    const auto glass = (glassArea() * scale()).toNearestInt();
    menuOpen = true;
    repaint();
    menu.showMenuAsync(juce::PopupMenu::Options()
                           .withTargetComponent(this)
                           .withTargetScreenArea(parent != nullptr ? parent->getLocalArea(this, glass)
                                                                   : localAreaToGlobal(glass))
                           .withMinimumWidth(glass.getWidth())
                           .withMaximumNumColumns(1)
                           .withPreferredPopupDirection(juce::PopupMenu::Options::PopupDirection::downwards)
                           .withParentComponent(parent),
                       [safe = SafePointer<TopBar>(this)](int id) {
                           if (safe == nullptr) return;
                           safe->menuOpen = false;
                           if (id == 0) safe->menuClosedAt = juce::Time::getMillisecondCounter();
                           safe->menuChosen(id);
                           safe->repaint();
                       });
}

void TopBar::menuChosen(int id) {
    const auto s = presets.slot(presets.active());
    const auto& list = presets.list();
    if (id == kList && listChoice >= 0 && listChoice < (int)list.size()) presets.load(list[(size_t)listChoice]);
    else if (id == kSave) report(presets.save(), "Saved " + s.name);
    else if (id == kSaveAs) openSaveBox(false);
    else if (id == kRename) openSaveBox(true);
    else if (id == kDelete) report(presets.remove(), "Moved " + s.name + " to the bin");
    else if (id == kImport) importPresets();
    else if (id == kExportOne) exportPreset(false);
    else if (id == kExportAll) exportPreset(true);
    frame = 2;
    update();
}

void TopBar::report(const juce::Result& r, const juce::String& done) {
    if (notify) notify(r.wasOk() ? done : r.getErrorMessage());
    frame = 2;
    update();
}

void TopBar::openSaveBox(bool rename) {
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    auto box = std::make_unique<SaveBox>(presets, rename);
    box->onDone = [safe = SafePointer<TopBar>(this), rename](const juce::String& name, bool withInput) {
        if (safe == nullptr) return;
        if (rename) safe->report(safe->presets.rename(name), "Renamed to " + name.trim());
        else safe->report(safe->presets.saveAsNew(name, withInput), "Saved " + name.trim());
    };
    const auto glass = (glassArea() * scale()).toNearestInt() + getPosition();
    juce::CallOutBox::launchAsynchronously(std::move(box), glass, parent);
}

void TopBar::importPresets() {
    chooser = std::make_unique<juce::FileChooser>(
        "Import presets", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        juce::String("*") + Presets::kExtension + ";*.zip");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::canSelectMultipleItems,
                         [safe = SafePointer<TopBar>(this)](const juce::FileChooser& fc) {
                             if (safe == nullptr || fc.getResults().isEmpty()) return;
                             int n = 0;
                             const auto r = safe->presets.importFiles(fc.getResults(), n);
                             const auto done = "Imported " + juce::String(n) + (n == 1 ? " preset" : " presets");
                             if (r.failed() && n > 0)
                                 safe->report(juce::Result::fail(done + "; " + r.getErrorMessage()), {});
                             else
                                 safe->report(r, done);
                         });
}

void TopBar::exportPreset(bool all) {
    const auto s = presets.slot(presets.active());
    const auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    const auto suggested =
        all ? docs.getChildFile(lab.getName() + " presets.zip")
            : docs.getChildFile(juce::File::createLegalFileName(s.name.isEmpty() ? juce::String("Preset") : s.name) +
                                Presets::kExtension);
    const auto pattern = all ? juce::String("*.zip") : juce::String("*") + Presets::kExtension;
    chooser = std::make_unique<juce::FileChooser>(all ? "Export all your presets" : "Export this preset", suggested,
                                                  pattern);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::warnAboutOverwriting,
                         [safe = SafePointer<TopBar>(this), all](const juce::FileChooser& fc) {
                             auto file = fc.getResult();
                             if (safe == nullptr || file == juce::File()) return;
                             file = file.withFileExtension(all ? ".zip" : Presets::kExtension);
                             const auto r = all ? safe->presets.exportYours(file) : safe->presets.exportCurrent(file);
                             safe->report(r, "Exported " + file.getFileName());
                         });
}

// ---- painting, in bar units

void TopBar::paint(juce::Graphics& g) {
    g.fillAll(kInk);
    g.setColour(juce::Colours::black);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
    g.addTransform(juce::AffineTransform::scale(scale()));
    paintSlots(g);
    paintCopy(g);
    paintBlind(g);
    paintWindow(g);
    paintGear(g);
}

void TopBar::paintSlots(juce::Graphics& g) const {
    g.setColour(kLine);
    g.drawRoundedRectangle(juce::Rectangle<float>(14, 9, 85, 34).reduced(0.5f), 7.0f, 1.0f);
    for (int i = 0; i < 2; ++i) {
        const auto h = i == 0 ? Hit::slotA : Hit::slotB;
        const auto r = area(h);
        const bool playing = presets.active() == (blind.on ? blind.slotFor(i) : i);
        if (playing || hover == h) {
            g.setColour(playing ? kAmber : kHover);
            g.fillRoundedRectangle(r, 4.0f);
        }
        g.setColour(playing ? kInk : kText);
        g.setFont(font(13.0f, true));
        g.drawText(blind.on ? (i == 0 ? "X" : "Y") : slotName(i), r, juce::Justification::centred);
    }
}

void TopBar::paintCopy(juce::Graphics& g) const {
    const auto r = area(Hit::copy);
    const bool on = enabled(Hit::copy);
    g.setColour(on && hover == Hit::copy ? kDim : kLine);
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    const auto c = on ? kText : kText.withAlpha(0.3f);
    g.setColour(c);
    stroke(g, copyIcon(), {r.getX() + 10.0f, r.getCentreY() - 7.0f, 14.0f, 14.0f});
    const int a = blind.on ? 0 : presets.active();  // blind: not telling which plays
    g.setFont(font(12.0f, true));
    auto letter = [&](float x) { return juce::Rectangle<float>(r.getX() + x, r.getY(), 12.0f, r.getHeight()); };
    g.drawText(slotName(a), letter(29.0f), juce::Justification::centred);
    stroke(g, arrowIcon(), {r.getX() + 42.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f});
    g.drawText(slotName(1 - a), letter(55.0f), juce::Justification::centred);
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
    stroke(g, eyeOffIcon(), r.withSizeKeepingCentre(16.0f, 16.0f));
}

void TopBar::paintWindow(juce::Graphics& g) const {
    g.setColour(kScreen);
    const auto glass = glassArea();
    g.fillRoundedRectangle(glass, 6.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.8f), 0.0f, glass.getY(),
                                           juce::Colours::black.withAlpha(0.0f), 0.0f, glass.getY() + 8.0f, false));
    g.fillRoundedRectangle(glass, 6.0f);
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
    const auto model = presets.modelName(shown.model).toUpperCase();
    const float modelW = juce::GlyphArrangement::getStringWidth(modelFont, model) + 2.0f;
    g.setColour(kBrass);
    g.setFont(modelFont);
    g.drawText(model, r.removeFromRight(modelW), juce::Justification::centredRight);
    if (shown.name.isNotEmpty() && shown.edited) {
        r.removeFromRight(10.0f);
        const auto tagFont = font(10.0f, true, 0.1f);
        const float w = juce::GlyphArrangement::getStringWidth(tagFont, "EDITED") + 10.0f;
        const auto tag = r.removeFromRight(w).withSizeKeepingCentre(w, 16.0f);
        g.setColour(kBrass);
        g.fillRoundedRectangle(tag, 3.0f);
        g.setColour(kScreen);
        g.setFont(tagFont);
        g.drawText("EDITED", tag, juce::Justification::centred);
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

void TopBar::paintGear(juce::Graphics& g) const {
    g.setColour(hover == Hit::gear ? kAmber : kText);
    g.fillPath(gearIcon(area(Hit::gear).reduced(10.0f)));
}

// ---- naming a preset

SaveBox::SaveBox(Presets& p, bool rename) : presets(p), renaming(rename) {
    const int a = presets.active();
    const auto s = presets.slot(a);
    model = presets.modelName(s.model).toUpperCase();
    title.setText(rename ? juce::String("Rename preset") : "Save slot " + slotName(a) + " as a new preset",
                  juce::dontSendNotification);
    title.setFont(font(14.0f, true));
    title.setColour(juce::Label::textColourId, kText);
    nameLabel.setText("Name", juce::dontSendNotification);
    nameLabel.setFont(font(12.0f, false));
    nameLabel.setColour(juce::Label::textColourId, kDim);
    hint.setText("Off: loading it keeps your guitar's level", juce::dontSendNotification);
    hint.setFont(font(12.0f, false));
    hint.setColour(juce::Label::textColourId, kDim);

    const auto base = s.name.isEmpty() ? juce::String("My preset") : s.user ? s.name : s.name + " 2";
    name.setText(rename ? s.name : presets.freeName(base), false);
    name.setFont(font(14.0f, false));
    name.setIndents(8, 7);
    name.setColour(juce::TextEditor::backgroundColourId, kInk);
    name.setColour(juce::TextEditor::textColourId, kText);
    name.setColour(juce::TextEditor::outlineColourId, kLine);
    name.setColour(juce::TextEditor::focusedOutlineColourId, kAmber);
    name.setColour(juce::TextEditor::highlightColourId, kAmber.withAlpha(0.35f));
    name.setColour(juce::CaretComponent::caretColourId, kAmber);
    name.onTextChange = [this] { nameChanged(); };
    name.onReturnKey = [this] { commit(); };
    name.onEscapeKey = [this] {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    };

    withInput.setColour(juce::ToggleButton::tickColourId, kAmber);
    withInput.setColour(juce::ToggleButton::textColourId, kText);
    withInput.setColour(juce::ToggleButton::tickDisabledColourId, kDim);
    styleButton(cancel);
    styleButton(ok);
    ok.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
    cancel.onClick = [this] {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    };
    ok.onClick = [this] { commit(); };

    for (auto* c : std::initializer_list<juce::Component*>{&title, &nameLabel, &name, &cancel, &ok})
        addAndMakeVisible(c);
    if (!renaming) {
        addAndMakeVisible(withInput);
        addAndMakeVisible(hint);
    }
    setSize(380, renaming ? 152 : 208);
    nameChanged();
}

void SaveBox::nameChanged() {
    const auto clean = name.getText().trim();
    const bool taken = presets.find(clean, true) != nullptr;
    if (renaming) {
        ok.setButtonText("Rename");
        ok.setEnabled(clean.isNotEmpty() && (!taken || clean == presets.slot(presets.active()).name));
    } else {
        ok.setButtonText(taken ? "Overwrite" : "Save");
        ok.setEnabled(clean.isNotEmpty());
    }
}

void SaveBox::commit() {
    if (!ok.isEnabled()) return;
    const auto done = onDone;
    const auto text = name.getText();
    const bool input = withInput.getToggleState();
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    if (done) done(text, input);
}

void SaveBox::parentHierarchyChanged() {
    if (!isShowing()) return;
    juce::Timer::callAfterDelay(30, [safe = SafePointer<juce::TextEditor>(&name)] {
        if (safe == nullptr) return;
        safe->grabKeyboardFocus();
        safe->selectAll();
    });
}

void SaveBox::resized() {
    auto r = getLocalBounds().reduced(16, 14);
    title.setBounds(r.removeFromTop(20).withTrimmedRight(90));
    r.removeFromTop(10);
    nameLabel.setBounds(r.removeFromTop(16));
    r.removeFromTop(4);
    name.setBounds(r.removeFromTop(30));
    r.removeFromTop(12);
    if (!renaming) {
        withInput.setBounds(r.removeFromTop(22));
        hint.setBounds(r.removeFromTop(16).withTrimmedLeft(26));
    }
    auto buttons = r.removeFromBottom(30);
    ok.setBounds(buttons.removeFromRight(96));
    buttons.removeFromRight(8);
    cancel.setBounds(buttons.removeFromRight(84));
}

void SaveBox::paint(juce::Graphics& g) {
    g.fillAll(kPanel);
    g.setColour(kDim);
    g.setFont(font(10.0f, true, 0.12f));
    g.drawText(model, getLocalBounds().reduced(16, 14).removeFromTop(20), juce::Justification::centredRight);
}

// ---- the toast

void Toast::show(const juce::String& line) {
    text = line;
    setVisible(true);
    repaint();
    startTimer(2600);
}

void Toast::timerCallback() {
    stopTimer();
    setVisible(false);
}

void Toast::paint(juce::Graphics& g) {
    const float s = scale;
    const auto f = font(13.0f * s, false);
    const float textW = juce::GlyphArrangement::getStringWidth(f, text);
    const float w = juce::jmin((float)getWidth() - 20.0f * s, textW + 36.0f * s);
    const float h = 36.0f * s;
    const auto r = juce::Rectangle<float>(((float)getWidth() - w) / 2.0f, (float)getHeight() - h - 4.0f * s, w, h);
    g.setColour(juce::Colours::black.withAlpha(0.4f));
    g.fillRoundedRectangle(r.translated(0.0f, 3.0f * s), h / 2.0f);
    g.setColour(kRaised);
    g.fillRoundedRectangle(r, h / 2.0f);
    g.setColour(kLine);
    g.drawRoundedRectangle(r.reduced(0.5f), h / 2.0f, 1.0f);
    g.setColour(kText);
    g.setFont(f);
    g.drawText(text, r.reduced(18.0f * s, 0.0f), juce::Justification::centred, true);
}

}  // namespace ui
