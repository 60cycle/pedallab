#include "AbSlots.h"

#include "LabProcessor.h"
#include "Sounds.h"

namespace {
const juce::Identifier kAb{"ab"}, kActive{"active"}, kUser{"user"}, kBaseline{"baseline"}, kSound{"sound"};
const juce::Identifier& kName = Sounds::kName;
const juce::Identifier kSlots[] = {"A", "B"};

// `sound` as a tree of another type (a slot's baseline or kept sound).
juce::ValueTree retyped(const juce::Identifier& type, const juce::ValueTree& sound) {
    juce::ValueTree t(type);
    t.copyPropertiesAndChildrenFrom(sound, nullptr);
    return t;
}

void replaceChild(juce::ValueTree parent, const juce::ValueTree& child) {
    parent.removeChild(parent.getChildWithName(child.getType()), nullptr);
    parent.appendChild(child, nullptr);
}
}  // namespace

AbSlots::AbSlots(LabProcessor& l, Sounds& s) : lab(l), sounds(s) {}

juce::ValueTree AbSlots::abTree() const { return lab.apvts.state.getOrCreateChildWithName(kAb, nullptr); }

juce::ValueTree AbSlots::slotTree(int index) const {
    return abTree().getOrCreateChildWithName(kSlots[juce::jlimit(0, 1, index)], nullptr);
}

int AbSlots::active() const { return juce::jlimit(0, 1, (int)abTree().getProperty(kActive, 0)); }

AbSlots::Slot AbSlots::slot(int index) const {
    const bool playing = index == active();
    const auto t = slotTree(index);
    const auto kept = t.getChildWithName(kSound);
    if (!playing && !kept.isValid()) return slot(active());  // never played: it starts as a copy
    const auto preset = t.getChildWithName(kBaseline);
    Slot s;
    s.name = t[kName].toString();
    s.user = t[kUser];
    s.model = playing ? lab.modelId() : kept[Sounds::kModel].toString();
    s.edited = preset.isValid() ? !(playing ? sounds.playsLike(preset) : sounds.same(kept, preset))
                                : s.name.isNotEmpty();  // a deleted preset's
    return s;
}

void AbSlots::setPreset(juce::ValueTree slot, const juce::String& name, bool user, const juce::ValueTree& sound) {
    slot.setProperty(kName, name, nullptr);
    slot.setProperty(kUser, user, nullptr);
    slot.removeChild(slot.getChildWithName(kBaseline), nullptr);
    if (sound.isValid()) slot.appendChild(retyped(kBaseline, sound), nullptr);
}

void AbSlots::select(int index) {
    const int now = active();
    if (index == now || index < 0 || index > 1) return;
    auto from = slotTree(now), to = slotTree(index);
    const auto keep = retyped(kSound, sounds.capture(true));
    if (const auto kept = to.getChildWithName(kSound); kept.isValid()) {
        sounds.apply(kept);
        to.removeChild(kept, nullptr);
    } else {  // its first time: a copy of what plays
        setPreset(to, from[kName], from[kUser], from.getChildWithName(kBaseline));
    }
    replaceChild(from, keep);
    abTree().setProperty(kActive, index, nullptr);
    lab.stateChanged();
}

void AbSlots::copyToOther() {
    const auto from = slotTree(active());
    auto to = slotTree(1 - active());
    setPreset(to, from[kName], from[kUser], from.getChildWithName(kBaseline));
    replaceChild(to, retyped(kSound, sounds.capture(true)));
    lab.stateChanged();
}

void AbSlots::play(const juce::String& name, bool user, const juce::ValueTree& sound) {
    setPreset(slotTree(active()), name, user, sound);
}

juce::ValueTree AbSlots::playingPreset() const { return slotTree(active()).getChildWithName(kBaseline); }

void AbSlots::renamed(const juce::String& from, const juce::String& to) {
    for (int i = 0; i < 2; ++i) {
        auto t = slotTree(i);
        if ((bool)t[kUser] && t[kName].toString() == from) {
            t.setProperty(kName, to, nullptr);
            t.getChildWithName(kBaseline).setProperty(kName, to, nullptr);
        }
    }
}

void AbSlots::removed(const juce::String& name) {
    for (int i = 0; i < 2; ++i) {  // what plays stays, now unsaved
        auto t = slotTree(i);
        if ((bool)t[kUser] && t[kName].toString() == name) t.removeChild(t.getChildWithName(kBaseline), nullptr);
    }
}
