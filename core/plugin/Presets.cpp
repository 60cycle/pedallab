#include "Presets.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "LabParameters.h"
#include "LabProcessor.h"

namespace {
const juce::Identifier kPreset{"Preset"}, kParams{"params"}, kDev{"dev"};
const juce::Identifier kName{"name"}, kLab{"lab"}, kModel{"model"}, kInput{"input"}, kVersion{"version"};
const juce::Identifier kAb{"ab"}, kActive{"active"}, kUser{"user"}, kBaseline{"baseline"}, kSound{"sound"};
const juce::Identifier kSlots[] = {"A", "B"};
constexpr float kSame = 1e-3f;  // two values, 0..1, closer than this are the same setting
constexpr double kSameGuts = 1e-5;  // two Guts values closer than this, relatively, are the same

// Six significant digits: 0.15, not the 0.14999998 a round trip through 0..1 left.
template <typename T>
juce::String sixDigits(T value) {
    char text[32];
    const auto end = std::to_chars(text, text + sizeof(text), value, std::chars_format::general, 6).ptr;
    return juce::String(text, (size_t)(end - text));
}

// A sound's value for a parameter, in its own units: what it holds, or the default.
float valueIn(const juce::ValueTree& sound, const juce::RangedAudioParameter& p) {
    const auto v = sound.getChildWithName(kParams).getProperty(juce::Identifier(p.paramID));
    return v.isVoid() ? p.convertFrom0to1(p.getDefaultValue()) : (float)v;
}

// A sound's Guts values: its model's node in its "dev" child (invalid if none: the model's own).
juce::ValueTree gutsIn(const juce::ValueTree& sound) {
    const auto model = sound[kModel].toString();
    return model.isEmpty() ? juce::ValueTree() : sound.getChildWithName(kDev).getChildWithName(model);
}

bool sameGuts(const juce::NamedValueSet& a, const juce::NamedValueSet& b) {
    if (a.size() != b.size()) return false;
    for (const auto& v : a) {
        const auto* other = b.getVarPointer(v.name);
        if (other == nullptr) return false;
        const double x = v.value, y = *other;
        if (std::abs(x - y) > kSameGuts * juce::jmax(std::abs(x), std::abs(y))) return false;
    }
    return true;
}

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

Presets::Presets(LabProcessor& l) : lab(l) {
    for (const auto& f : lab.factoryPresets()) {
        juce::ValueTree sound(kPreset);
        sound.setProperty(kVersion, 1, nullptr);
        sound.setProperty(kName, juce::String::fromUTF8(f.name), nullptr);
        sound.setProperty(kLab, lab.getName(), nullptr);
        sound.setProperty(kModel, juce::String(f.model), nullptr);
        sound.setProperty(kInput, false, nullptr);
        juce::ValueTree values(kParams);
        for (const auto& [id, value] : f.values) {
            jassert(lab.apvts.getParameter(id) != nullptr);  // a parameter the lab has
            values.setProperty(id, value, nullptr);
        }
        sound.appendChild(values, nullptr);
        jassert(modelName(f.model).isNotEmpty());  // a model the lab has
        all.push_back({sound[kName].toString(), false, sound, {}});
    }
    numFactory = all.size();
    rescan();
}

// ---- the list

juce::File Presets::makerFolder() {
    auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    base = base.getChildFile("Application Support");
#endif
    return base.getChildFile("60 Cycle");
}

juce::File Presets::folder() const { return makerFolder().getChildFile(lab.getName()).getChildFile("Presets"); }

void Presets::rescan() {
    all.resize(numFactory);
    std::vector<Preset> yours;
    for (const auto& f : folder().findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension)) {
        juce::String error;
        const auto sound = readFile(f, error);
        if (sound.isValid()) yours.push_back({sound[kName].toString(), true, sound, f});
    }
    std::sort(yours.begin(), yours.end(),
              [](const Preset& a, const Preset& b) { return a.name.compareNatural(b.name) < 0; });
    all.insert(all.end(), yours.begin(), yours.end());
}

int Presets::indexOf(const juce::String& name, bool user) const {
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].user == user && all[i].name == name) return (int)i;
    return -1;
}

const Presets::Preset* Presets::find(const juce::String& name, bool user) const {
    const int i = indexOf(name, user);
    return i < 0 ? nullptr : &all[(size_t)i];
}

juce::String Presets::modelName(const juce::String& modelId) const {
    for (const auto& m : lab.labModels())
        if (m.id == modelId) return m.name;
    return {};
}

juce::String Presets::freeName(const juce::String& base) const {
    auto stem = base.trim().isEmpty() ? juce::String("Preset") : base.trim();
    if (find(stem, true) == nullptr) return stem;
    // "Funk 2" taken: "Funk 3", not "Funk 2 2".
    int n = 1;
    const auto last = stem.fromLastOccurrenceOf(" ", false, false);
    if (stem.containsChar(' ') && last.isNotEmpty() && last.containsOnly("0123456789") && last.length() < 9) {
        n = last.getIntValue();
        stem = stem.upToLastOccurrenceOf(" ", false, false).trimEnd();
    }
    for (int i = juce::jmax(2, n + 1);; ++i)
        if (find(stem + " " + juce::String(i), true) == nullptr) return stem + " " + juce::String(i);
}

// ---- sounds

bool Presets::isInput(const juce::String& paramId) {
    return paramId == params::id::source || paramId == params::id::drive;
}

juce::Array<juce::RangedAudioParameter*> Presets::soundParameters() const {
    const auto setup = lab.setupParameterIds();
    juce::Array<juce::RangedAudioParameter*> out;
    for (auto* p : lab.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p))
            if (r->paramID != params::id::quality && !setup.contains(r->paramID)) out.add(r);
    return out;
}

juce::ValueTree Presets::capture(bool withInput) const {
    juce::ValueTree sound(kPreset);
    sound.setProperty(kVersion, 1, nullptr);
    sound.setProperty(kLab, lab.getName(), nullptr);
    sound.setProperty(kModel, lab.modelId(), nullptr);
    sound.setProperty(kInput, withInput, nullptr);
    juce::ValueTree values(kParams);
    for (auto* p : soundParameters())
        if (withInput || !isInput(p->paramID))
            values.setProperty(p->paramID, p->convertFrom0to1(p->getValue()), nullptr);
    sound.appendChild(values, nullptr);
    // Every Guts value, the model's own too: a sound stays the same when a model's own change.
    juce::ValueTree dev(kDev);
    if (const auto model = lab.modelId(); model.isNotEmpty()) {
        const auto values = lab.gutsValues(model, lab.apvts.state.getChildWithName(kDev).getChildWithName(model));
        juce::ValueTree node(model);
        for (const auto& v : values) node.setProperty(v.name, v.value, nullptr);
        if (node.getNumProperties() > 0) dev.appendChild(node, nullptr);
    }
    sound.appendChild(dev, nullptr);
    return sound;
}

void Presets::apply(const juce::ValueTree& sound) {
    const bool withInput = sound[kInput];
    for (auto* p : soundParameters()) {
        if (!withInput && isInput(p->paramID)) continue;
        const float target = p->convertTo0to1(valueIn(sound, *p));
        if (std::abs(target - p->getValue()) < 1e-6f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost(target);
        p->endChangeGesture();
    }
    const juce::String model = sound[kModel];
    if (modelName(model).isEmpty()) return;
    // Its model's Guts values (the other models' stay), in the state as those that differ from the
    // model's own: the circuit is rebuilt with them, by the model's change or else here.
    bool gutsChanged = false;
    const auto guts = gutsOf(sound);
    auto dev = lab.apvts.state.getChildWithName(kDev);
    if (const auto now = dev.getChildWithName(model); !sameGuts(lab.gutsValues(model, now), guts)) {
        if (!dev.isValid()) {
            dev = juce::ValueTree(kDev);
            lab.apvts.state.appendChild(dev, nullptr);
        }
        dev.removeChild(now, nullptr);
        if (const auto changed = changedGuts(model, guts); changed.getNumProperties() > 0)
            dev.appendChild(changed, nullptr);
        gutsChanged = true;
    }
    if (model != lab.modelId()) lab.selectModel(model);
    else if (gutsChanged) lab.stateRestored();
}

// The same settings as `preset`, but for the parameters that move while playing.
bool Presets::same(const juce::ValueTree& sound, const juce::ValueTree& preset) const {
    if (sound[kModel].toString() != preset[kModel].toString()) return false;
    const bool withInput = preset[kInput];
    const auto playing = lab.playingParameterIds();
    for (auto* p : soundParameters()) {
        if ((!withInput && isInput(p->paramID)) || playing.contains(p->paramID)) continue;
        const float a = p->convertTo0to1(valueIn(sound, *p)), b = p->convertTo0to1(valueIn(preset, *p));
        if (std::abs(a - b) > kSame) return false;
    }
    return sameGuts(gutsOf(sound), gutsOf(preset));
}

juce::NamedValueSet Presets::gutsOf(const juce::ValueTree& sound) const {
    return lab.gutsValues(sound[kModel].toString(), gutsIn(sound));
}

// The fewest values that give `values` for `model`: those that differ from the model's own.
juce::ValueTree Presets::changedGuts(const juce::String& model, const juce::NamedValueSet& values) const {
    juce::ValueTree node(model);
    for (const auto& v : values) node.setProperty(v.name, v.value, nullptr);
    for (const auto& v : values) {
        node.removeProperty(v.name, nullptr);
        if (!sameGuts(lab.gutsValues(model, node), values)) node.setProperty(v.name, v.value, nullptr);
    }
    return node;
}

// ---- files

juce::ValueTree Presets::readXml(const juce::String& text, juce::String& error) const {
    const auto xml = juce::XmlDocument::parse(text);
    auto sound = xml != nullptr ? juce::ValueTree::fromXml(*xml) : juce::ValueTree();
    if (!sound.hasType(kPreset)) {
        error = "not a preset";
        return {};
    }
    if (sound[kLab].toString() != lab.getName()) {
        error = "a preset for " + (sound[kLab].toString().isEmpty() ? "another plugin" : sound[kLab].toString());
        return {};
    }
    if (modelName(sound[kModel]).isEmpty()) {
        error = "its model is not in this version";
        return {};
    }
    // Its Guts values: its model's, numbers only (one it lacks: the model's own).
    juce::ValueTree dev(kDev);
    if (const auto guts = gutsIn(sound); guts.isValid()) {
        juce::ValueTree clean(guts.getType());
        for (int i = 0; i < guts.getNumProperties(); ++i) {
            const auto key = guts.getPropertyName(i);
            const auto number = guts[key].toString().trim();
            auto rest = number.getCharPointer();
            const double v = juce::CharacterFunctions::readDoubleValue(rest);
            if (number.isNotEmpty() && rest.isEmpty() && std::isfinite(v)) clean.setProperty(key, v, nullptr);
        }
        if (clean.getNumProperties() > 0) dev.appendChild(clean, nullptr);
    }
    sound.removeChild(sound.getChildWithName(kDev), nullptr);
    sound.appendChild(dev, nullptr);
    if (sound[kName].toString().trim().isEmpty()) sound.setProperty(kName, "Preset", nullptr);
    return sound;
}

juce::ValueTree Presets::readFile(const juce::File& file, juce::String& error) const {
    return readXml(file.loadFileAsString(), error);
}

juce::Result Presets::write(const juce::ValueTree& sound, const juce::File& file) const {
    if (!file.getParentDirectory().createDirectory())
        return juce::Result::fail("Couldn't make the folder " + file.getParentDirectory().getFullPathName());
    // Each value to six significant digits.
    auto copy = sound.createCopy();
    auto values = copy.getChildWithName(kParams);
    for (int i = 0; i < values.getNumProperties(); ++i) {
        const auto key = values.getPropertyName(i);
        values.setProperty(key, sixDigits((float)values[key]), nullptr);
    }
    if (auto guts = gutsIn(copy); guts.isValid())
        for (int i = 0; i < guts.getNumProperties(); ++i) {
            const auto key = guts.getPropertyName(i);
            guts.setProperty(key, sixDigits((double)guts[key]), nullptr);
        }
    const auto xml = copy.createXml();
    if (xml == nullptr || !xml->writeTo(file)) return juce::Result::fail("Couldn't write " + file.getFullPathName());
    return juce::Result::ok();
}

// ---- the slots

juce::ValueTree Presets::abTree() const { return lab.apvts.state.getOrCreateChildWithName(kAb, nullptr); }

juce::ValueTree Presets::slotTree(int index) const {
    return abTree().getOrCreateChildWithName(kSlots[juce::jlimit(0, 1, index)], nullptr);
}

int Presets::active() const { return juce::jlimit(0, 1, (int)abTree().getProperty(kActive, 0)); }

Presets::Slot Presets::slot(int index) const {
    const bool playing = index == active();
    const auto t = slotTree(index);
    const auto kept = t.getChildWithName(kSound);
    if (!playing && !kept.isValid()) return slot(active());  // never played: it starts as a copy
    const auto sound = playing ? capture(true) : kept;
    const auto preset = t.getChildWithName(kBaseline);
    Slot s;
    s.name = t[kName].toString();
    s.user = t[kUser];
    s.model = sound[kModel].toString();
    s.edited = preset.isValid() ? !same(sound, preset) : s.name.isNotEmpty();  // a deleted preset's
    return s;
}

void Presets::setPreset(juce::ValueTree slot, const juce::String& name, bool user, const juce::ValueTree& sound) {
    slot.setProperty(kName, name, nullptr);
    slot.setProperty(kUser, user, nullptr);
    slot.removeChild(slot.getChildWithName(kBaseline), nullptr);
    if (sound.isValid()) slot.appendChild(retyped(kBaseline, sound), nullptr);
}

void Presets::select(int index) {
    const int now = active();
    if (index == now || index < 0 || index > 1) return;
    auto from = slotTree(now), to = slotTree(index);
    const auto keep = retyped(kSound, capture(true));
    if (const auto kept = to.getChildWithName(kSound); kept.isValid()) {
        apply(kept);
        to.removeChild(kept, nullptr);
    } else {  // its first time: a copy of what plays
        setPreset(to, from[kName], from[kUser], from.getChildWithName(kBaseline));
    }
    replaceChild(from, keep);
    abTree().setProperty(kActive, index, nullptr);
    changed();
}

void Presets::copyToOther() {
    const auto from = slotTree(active());
    auto to = slotTree(1 - active());
    setPreset(to, from[kName], from[kUser], from.getChildWithName(kBaseline));
    replaceChild(to, retyped(kSound, capture(true)));
    changed();
}

// ---- the slot playing and its preset

void Presets::load(const Preset& preset) {
    const auto sound = preset.sound;  // `preset` may go with a rescan
    const auto name = preset.name;
    const bool user = preset.user;
    apply(sound);
    setPreset(slotTree(active()), name, user, sound);
    changed();
}

juce::Result Presets::saveAsNew(const juce::String& name, bool withInput) {
    const auto clean = name.trim();
    if (clean.isEmpty()) return juce::Result::fail("A preset needs a name");
    auto sound = capture(withInput);
    sound.setProperty(kName, clean, nullptr);
    juce::File file;
    if (const auto* existing = find(clean, true)) file = existing->file;
    else {
        file = folder().getChildFile(juce::File::createLegalFileName(clean) + kExtension);
        if (file.exists()) file = file.getNonexistentSibling(false);
    }
    if (auto r = write(sound, file); r.failed()) return r;
    rescan();
    setPreset(slotTree(active()), clean, true, sound);
    changed();
    return juce::Result::ok();
}

bool Presets::canSave() const {
    const auto s = slot(active());
    return s.user && s.edited && find(s.name, true) != nullptr;
}

juce::Result Presets::save() {
    const auto s = slot(active());
    const auto* preset = s.user ? find(s.name, true) : nullptr;
    if (preset == nullptr) return juce::Result::fail("Only your own presets can be saved over");
    auto sound = capture((bool)preset->sound[kInput]);
    sound.setProperty(kName, s.name, nullptr);
    if (auto r = write(sound, preset->file); r.failed()) return r;
    rescan();
    setPreset(slotTree(active()), s.name, true, sound);
    changed();
    return juce::Result::ok();
}

juce::Result Presets::rename(const juce::String& newName) {
    const auto s = slot(active());
    const auto* preset = s.user ? find(s.name, true) : nullptr;
    const auto clean = newName.trim();
    if (preset == nullptr) return juce::Result::fail("Only your own presets can be renamed");
    if (clean.isEmpty()) return juce::Result::fail("A preset needs a name");
    if (clean == s.name) return juce::Result::ok();
    if (find(clean, true) != nullptr) return juce::Result::fail("You have a preset called " + clean);
    auto sound = preset->sound.createCopy();
    const auto oldFile = preset->file;
    sound.setProperty(kName, clean, nullptr);
    auto file = folder().getChildFile(juce::File::createLegalFileName(clean) + kExtension);
    if (file.exists() && file != oldFile) file = file.getNonexistentSibling(false);
    if (auto r = write(sound, file); r.failed()) return r;
    if (file != oldFile) oldFile.deleteFile();
    for (int i = 0; i < 2; ++i) {  // both slots follow it
        auto t = slotTree(i);
        if ((bool)t[kUser] && t[kName].toString() == s.name) {
            t.setProperty(kName, clean, nullptr);
            t.getChildWithName(kBaseline).setProperty(kName, clean, nullptr);
        }
    }
    rescan();
    changed();
    return juce::Result::ok();
}

juce::Result Presets::remove() {
    const auto s = slot(active());
    const auto* preset = s.user ? find(s.name, true) : nullptr;
    if (preset == nullptr) return juce::Result::fail("Only your own presets can be deleted");
    if (!preset->file.moveToTrash()) return juce::Result::fail("Couldn't move " + s.name + " to the bin");
    for (int i = 0; i < 2; ++i) {  // what plays stays, now unsaved
        auto t = slotTree(i);
        if ((bool)t[kUser] && t[kName].toString() == s.name) t.removeChild(t.getChildWithName(kBaseline), nullptr);
    }
    rescan();
    changed();
    return juce::Result::ok();
}

juce::Result Presets::importFiles(const juce::Array<juce::File>& files, int& imported) {
    imported = 0;
    juce::StringArray problems;
    auto add = [&](juce::ValueTree sound, const juce::String& from, const juce::String& error) {
        if (!sound.isValid()) {
            problems.add(from + " is " + error);
            return;
        }
        const auto name = freeName(sound[kName]);
        sound.setProperty(kName, name, nullptr);
        auto file = folder().getChildFile(juce::File::createLegalFileName(name) + kExtension);
        if (file.exists()) file = file.getNonexistentSibling(false);
        if (auto r = write(sound, file); r.failed()) problems.add(r.getErrorMessage());
        else {
            ++imported;
            all.push_back({name, true, sound, file});  // so the next name is free too
        }
    };
    for (const auto& f : files) {
        juce::String error;
        if (f.hasFileExtension("zip")) {
            juce::ZipFile zip(f);
            for (int i = 0; i < zip.getNumEntries(); ++i) {
                const auto* entry = zip.getEntry(i);
                if (!entry->filename.endsWithIgnoreCase(kExtension)) continue;
                std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(i));
                const auto sound = in != nullptr ? readXml(in->readEntireStreamAsString(), error) : juce::ValueTree();
                add(sound, entry->filename, in != nullptr ? error : "unreadable");
            }
        } else {
            add(readFile(f, error), f.getFileName(), error);
        }
    }
    rescan();
    if (problems.isEmpty()) return juce::Result::ok();
    const auto more = problems.size() > 1 ? " (and " + juce::String(problems.size() - 1) + " more)" : juce::String();
    return juce::Result::fail(problems[0] + more);
}

juce::Result Presets::exportCurrent(const juce::File& file) const {
    const auto s = slot(active());
    const bool withInput = slotTree(active()).getChildWithName(kBaseline)[kInput];
    auto sound = capture(withInput);
    sound.setProperty(kName, s.name.isEmpty() ? juce::String("Preset") : s.name, nullptr);
    return write(sound, file);
}

juce::Result Presets::exportYours(const juce::File& zip) const {
    juce::ZipFile::Builder builder;
    int n = 0;
    for (const auto& p : all)
        if (p.user) {
            builder.addFile(p.file, 9, p.file.getFileName());
            ++n;
        }
    if (n == 0) return juce::Result::fail("You have no presets of your own yet");
    zip.deleteFile();
    juce::FileOutputStream out(zip);
    if (!out.openedOk() || !builder.writeToStream(out, nullptr))
        return juce::Result::fail("Couldn't write " + zip.getFullPathName());
    return juce::Result::ok();
}

void Presets::changed() { lab.stateChanged(); }
