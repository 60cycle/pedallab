#include "Dialogs.h"

#include <utility>

#include "AbSlots.h"
#include "LabProcessor.h"
#include "Presets.h"
#include "Theme.h"

namespace ui {

void dismissCallout(juce::Component& content) {
    if (auto* box = content.findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
}

// ---- a dialog

Dialog::Dialog(const juce::String& okText) {
    title.setFont(font(14.0f, true));
    ok.setButtonText(okText);
    ok.setToggleState(true, juce::dontSendNotification);  // amber: the one to press
    cancel.onClick = [this] { close(); };
    for (auto* c : std::initializer_list<juce::Component*>{&title, &cancel, &ok}) addAndMakeVisible(c);
}

void Dialog::paint(juce::Graphics& g) { g.fillAll(kPanel); }

juce::Rectangle<int> Dialog::placeButtons(int okWidth) {
    auto r = inside();
    auto buttons = r.removeFromBottom(30);
    ok.setBounds(buttons.removeFromRight(okWidth));
    buttons.removeFromRight(8);
    cancel.setBounds(buttons.removeFromRight(84));
    return r;
}

// ---- copying a slot into the other

ConfirmCopy::ConfirmCopy(int from, std::function<void()> copy) : Dialog("Copy"), onCopy(std::move(copy)) {
    const auto a = AbSlots::letter(from), b = AbSlots::letter(1 - from);
    title.setText("Copy " + a + " to " + b + "?", juce::dontSendNotification);
    note.setText(b + "'s settings are replaced by " + a + "'s.", juce::dontSendNotification);
    dimLabel(note, 13.0f);
    addAndMakeVisible(note);
    ok.onClick = [this] {
        const auto run = onCopy;
        close();
        if (run) run();
    };
    setSize(300, 112);
}

void ConfirmCopy::resized() {
    auto r = placeButtons(84);
    title.setBounds(r.removeFromTop(20));
    r.removeFromTop(2);
    note.setBounds(r.removeFromTop(20));
}

// ---- naming a preset

SaveBox::SaveBox(LabProcessor& lab, bool rename) : Dialog("Save"), presets(lab.presets()), renaming(rename) {
    const int a = presets.slots().active();
    const auto s = presets.slots().slot(a);
    model = lab.modelName(s.model).toUpperCase();
    title.setText(rename ? juce::String("Rename preset") : "Save slot " + AbSlots::letter(a) + " as a new preset",
                  juce::dontSendNotification);
    nameLabel.setText("Name", juce::dontSendNotification);
    dimLabel(nameLabel, 12.0f);
    hint.setText("Off: loading it keeps your guitar's level", juce::dontSendNotification);
    dimLabel(hint, 12.0f);

    // Font and colour before the text: a TextEditor styles text as it is added, and the box has no
    // look yet (in JUCE's, the name would start white).
    name.setFont(font(14.0f, false));
    name.setColour(juce::TextEditor::textColourId, kText);
    const auto base = s.name.isEmpty() ? juce::String("My preset") : s.user ? s.name : s.name + " 2";
    name.setText(rename ? s.name : presets.freeName(base), false);
    name.setIndents(8, 7);
    name.onTextChange = [this] { nameChanged(); };
    name.onReturnKey = [this] { commit(); };
    name.onEscapeKey = [this] { close(); };
    ok.onClick = [this] { commit(); };

    addAndMakeVisible(nameLabel);
    addAndMakeVisible(name);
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
        auto& slots = presets.slots();
        ok.setEnabled(clean.isNotEmpty() && (!taken || clean == slots.slot(slots.active()).name));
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
    close();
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
    auto r = placeButtons(96);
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
}

void SaveBox::paint(juce::Graphics& g) {
    Dialog::paint(g);
    g.setColour(kDim);
    g.setFont(font(10.0f, true, 0.12f));
    g.drawText(model, inside().removeFromTop(20), juce::Justification::centredRight);
}

}  // namespace ui
