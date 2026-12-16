// The top bar's menu, under the preset window: the presets, then saving, renaming, deleting,
// import and export (TopBar.h).
#include <utility>

#include "Dialogs.h"
#include "Theme.h"
#include "TopBar.h"

namespace ui {

namespace {
enum MenuId { kList = 10000, kSave, kSaveAs, kRename, kDelete, kImport, kExportOne, kExportAll };
constexpr int kListRows = 12;  // the preset list's rows before it scrolls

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

    PresetList(Look& l, std::vector<Row> r, std::function<void(int)> chosen)
        : CustomComponent(false), look(l), rows(std::move(r)), onChosen(std::move(chosen)), content(*this) {
        int w = 0;
        look.getIdealPopupMenuItemSize("Ag", false, -1, w, rowH);
        scrollUpDown(view, content);
        addAndMakeVisible(view);
    }

    void getIdealSize(int& width, int& height) override {
        const auto textFont = look.getPopupMenuFont();
        float widest = 0.0f;
        for (const auto& r : rows) {
            const auto tagFont = r.tag == r.tag.toUpperCase() ? font(10.0f, true, 0.1f) : font(12.0f, false);
            widest = juce::jmax(widest, textWidth(textFont, r.text) + textWidth(tagFont, r.tag));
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

    Look& look;
    std::vector<Row> rows;
    std::function<void(int)> onChosen;
    int rowH = 24;
    bool placed = false;
    juce::Viewport view;
    Content content;
};
}  // namespace

void TopBar::showMenu(juce::Component* parent) {
    presets.rescan();
    const auto s = slots.slot(slots.active());
    const auto& list = presets.list();
    std::vector<PresetList::Row> rows{{"Factory", {}}};
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& p = list[i];
        if (p.user && (i == 0 || !list[i - 1].user)) rows.push_back({"Yours", {}});
        const auto model = lab.modelName(p.sound[Sounds::kModel]).toUpperCase();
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
    const bool mine = presets.yours(s) != nullptr;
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

    const auto glass = glassArea().toNearestInt();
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
    const auto s = slots.slot(slots.active());
    const auto& list = presets.list();
    if (id == kList && listChoice >= 0 && listChoice < (int)list.size()) presets.load(list[(size_t)listChoice]);
    else if (id == kSave) report(presets.save(), "Saved " + s.name);
    else if (id == kSaveAs) openSaveBox(false);
    else if (id == kRename) openSaveBox(true);
    else if (id == kDelete) report(presets.remove(), "Moved " + s.name + " to the bin");
    else if (id == kImport) importPresets();
    else if (id == kExportOne) exportPreset(false);
    else if (id == kExportAll) exportPreset(true);
    refreshNow();
}

void TopBar::report(const juce::Result& r, const juce::String& done) {
    if (notify) notify(r.wasOk() ? done : r.getErrorMessage());
    refreshNow();
}

void TopBar::openSaveBox(bool rename) {
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    auto box = std::make_unique<SaveBox>(lab, rename);
    box->onDone = [safe = SafePointer<TopBar>(this), rename](const juce::String& name, bool withInput) {
        if (safe == nullptr) return;
        if (rename) safe->report(safe->presets.rename(name), "Renamed to " + name.trim());
        else safe->report(safe->presets.saveAsNew(name, withInput), "Saved " + name.trim());
    };
    const auto glass = glassArea().toNearestInt() + getPosition();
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
    const auto s = slots.slot(slots.active());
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

}  // namespace ui
