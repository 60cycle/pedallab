#include "Presets.h"

#include <algorithm>
#include <memory>

#include "LabProcessor.h"
#include "MakerFolder.h"

Presets::Presets(LabProcessor& l) : lab(l), sounds(l), ab(l, sounds) {
    for (const auto& f : lab.factoryPresets()) {
        const auto sound = sounds.factory(f);
        all.push_back({sound[Sounds::kName].toString(), false, sound, {}});
    }
    numFactory = all.size();
    rescan();
}

// ---- the list

juce::File Presets::folder() const { return makerFolder().getChildFile(lab.getName()).getChildFile("Presets"); }

void Presets::rescan() {
    all.resize(numFactory);
    std::vector<Preset> yours;
    for (const auto& f : folder().findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension)) {
        juce::String error;
        const auto sound = sounds.readFile(f, error);
        if (sound.isValid()) yours.push_back({sound[Sounds::kName].toString(), true, sound, f});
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

const Presets::Preset* Presets::yours(const AbSlots::Slot& slot) const {
    return slot.user ? find(slot.name, true) : nullptr;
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

juce::File Presets::fileFor(const juce::String& name, const juce::File& keep) const {
    auto file = folder().getChildFile(juce::File::createLegalFileName(name) + kExtension);
    if (file.exists() && file != keep) file = file.getNonexistentSibling(false);
    return file;
}

// ---- the slot playing and its preset

void Presets::load(const Preset& preset) {
    const auto sound = preset.sound;  // `preset` may go with a rescan
    const auto name = preset.name;
    const bool user = preset.user;
    sounds.apply(sound);
    ab.play(name, user, sound);
    lab.stateChanged();
}

juce::Result Presets::saveAsNew(const juce::String& name, bool withInput) {
    const auto clean = name.trim();
    if (clean.isEmpty()) return juce::Result::fail("A preset needs a name");
    auto sound = sounds.capture(withInput);
    sound.setProperty(Sounds::kName, clean, nullptr);
    const auto* existing = find(clean, true);
    const auto file = existing != nullptr ? existing->file : fileFor(clean);
    if (auto r = sounds.write(sound, file); r.failed()) return r;
    rescan();
    ab.play(clean, true, sound);
    lab.stateChanged();
    return juce::Result::ok();
}

bool Presets::canSave() const {
    const auto s = ab.slot(ab.active());
    return s.edited && yours(s) != nullptr;
}

juce::Result Presets::save() {
    const auto s = ab.slot(ab.active());
    const auto* preset = yours(s);
    if (preset == nullptr) return juce::Result::fail("Only your own presets can be saved over");
    auto sound = sounds.capture((bool)preset->sound[Sounds::kInput]);
    sound.setProperty(Sounds::kName, s.name, nullptr);
    if (auto r = sounds.write(sound, preset->file); r.failed()) return r;
    rescan();
    ab.play(s.name, true, sound);
    lab.stateChanged();
    return juce::Result::ok();
}

juce::Result Presets::rename(const juce::String& newName) {
    const auto s = ab.slot(ab.active());
    const auto* preset = yours(s);
    const auto clean = newName.trim();
    if (preset == nullptr) return juce::Result::fail("Only your own presets can be renamed");
    if (clean.isEmpty()) return juce::Result::fail("A preset needs a name");
    if (clean == s.name) return juce::Result::ok();
    if (find(clean, true) != nullptr) return juce::Result::fail("You have a preset called " + clean);
    auto sound = preset->sound.createCopy();
    const auto oldFile = preset->file;
    sound.setProperty(Sounds::kName, clean, nullptr);
    const auto file = fileFor(clean, oldFile);
    if (auto r = sounds.write(sound, file); r.failed()) return r;
    if (file != oldFile) oldFile.deleteFile();
    ab.renamed(s.name, clean);
    rescan();
    lab.stateChanged();
    return juce::Result::ok();
}

juce::Result Presets::remove() {
    const auto s = ab.slot(ab.active());
    const auto* preset = yours(s);
    if (preset == nullptr) return juce::Result::fail("Only your own presets can be deleted");
    if (!preset->file.moveToTrash()) return juce::Result::fail("Couldn't move " + s.name + " to the bin");
    ab.removed(s.name);
    rescan();
    lab.stateChanged();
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
        const auto name = freeName(sound[Sounds::kName]);
        sound.setProperty(Sounds::kName, name, nullptr);
        const auto file = fileFor(name);
        if (auto r = sounds.write(sound, file); r.failed()) problems.add(r.getErrorMessage());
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
                const auto sound = in != nullptr ? sounds.read(in->readEntireStreamAsString(), error) : juce::ValueTree();
                add(sound, entry->filename, in != nullptr ? error : "unreadable");
            }
        } else {
            add(sounds.readFile(f, error), f.getFileName(), error);
        }
    }
    rescan();
    if (problems.isEmpty()) return juce::Result::ok();
    const auto more = problems.size() > 1 ? " (and " + juce::String(problems.size() - 1) + " more)" : juce::String();
    return juce::Result::fail(problems[0] + more);
}

juce::Result Presets::exportCurrent(const juce::File& file) const {
    const auto s = ab.slot(ab.active());
    auto sound = sounds.capture((bool)ab.playingPreset()[Sounds::kInput]);
    sound.setProperty(Sounds::kName, s.name.isEmpty() ? juce::String("Preset") : s.name, nullptr);
    return sounds.write(sound, file);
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
