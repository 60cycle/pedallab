// Checks the presets and the A/B slots (Presets.h, AbSlots.h) as the top bar drives them: factory
// presets, the controls that move while playing, Guts values, saving, importing (names already
// taken, and files that are no preset), exporting, renaming, a project reloaded, and deleting. A
// stand-in lab has a lab's parameters (LabParameters.h), two models and their Guts values; the
// presets are in the run's own folder (Sandbox.h). No host reaches these: they start from the top
// bar.
//
// Deleting moves a preset to the bin: on Linux the run's own (HOME and XDG_DATA_HOME in its
// folder); elsewhere that check is left out, as it would fill yours.
//
//   presettest [dir]   with a dir: the preset files and states it made, there, for comparing runs
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include "Checks.h"
#include "LabParameters.h"
#include "LabProcessor.h"
#include "Sandbox.h"

using tools::check;

namespace {

constexpr const char* kTone = "tone";

// A lab with two models, Alpha (Guts values r1 and gain) and Beta (c1), a knob, the wah's pedal
// (it moves while playing) and the expression pedal's setup. It plays no sound.
class Lab final : public LabProcessor {
public:
    Lab() : LabProcessor("Lab", layout()) {}

    float value(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    void set(const char* id, float v) { params::set(apvts, id, v); }
    float defaultOf(const char* id) const {
        const auto* p = apvts.getParameter(id);
        return p->convertFrom0to1(p->getDefaultValue());
    }
    // A Guts value as the state keeps it (only those that differ from the model's own).
    void setGuts(const char* model, const char* key, double v) {
        auto node = apvts.state.getOrCreateChildWithName(kGuts, nullptr).getOrCreateChildWithName(model, nullptr);
        node.setProperty(key, v, nullptr);
    }
    juce::ValueTree gutsNode(const char* model) const {
        return apvts.state.getChildWithName(kGuts).getChildWithName(model);
    }
    juce::String stateXml() const { return apvts.state.toXmlString(); }

    int restores = 0;  // stateRestored(): the circuit rebuilt with new Guts values

    std::vector<LabModel> labModels() const override { return {{"alpha", "Alpha"}, {"beta", "Beta"}}; }
    void selectModel(const juce::String& id) override {
        if (id == "alpha" || id == "beta") saveModelId(id.toRawUTF8());
    }
    juce::NamedValueSet gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const override {
        std::vector<std::pair<const char*, double>> own;
        if (modelId == "alpha") own = {{"r1", 1000.0}, {"gain", 50.0}};
        else if (modelId == "beta") own = {{"c1", 1e-6}};
        juce::NamedValueSet v;
        for (const auto& [key, value] : own) v.set(key, changed.hasProperty(key) ? (double)changed[key] : value);
        return v;
    }
    juce::StringArray setupParameterIds() const override { return params::pedalSetupIds(); }
    juce::StringArray playingParameterIds() const override { return {params::id::pedal}; }
    std::vector<FactoryPreset> factoryPresets() const override {
        return {{"Clean", "alpha", {{kTone, 0.2f}}}, {"Dirty", "beta", {{kTone, 0.9f}, {params::id::output, -3.0f}}}};
    }
    void stateRestored() override { ++restores; }

    void prepareToPlay(double, int) override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0.0; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        l.add(params::sourceParameter(), params::driveParameter(-24.0f, 24.0f), params::outputParameter(-24.0f, 24.0f),
              params::qualityParameter(false), params::knobParameter(kTone, "Tone", 0.5f), params::pedalParameter(0.5f),
              params::expressionParameter());
        params::addPedalSetup(l);
        return l;
    }
};

bool near(double a, double b) { return std::abs(a - b) <= 1e-6 * std::max(1.0, std::abs(b)); }

juce::String describe(const AbSlots::Slot& s) {
    return (s.name.isEmpty() ? juce::String("(none)") : s.name) + (s.user ? " (yours)" : "") + ", " + s.model +
           (s.edited ? ", edited" : "");
}

juce::String names(const Presets& presets) {
    juce::StringArray out;
    for (const auto& p : presets.list()) out.add(p.name + (p.user ? "*" : ""));
    return out.joinIntoString(", ");
}

juce::String files(const juce::File& folder) {
    juce::StringArray out;
    for (const auto& f : folder.findChildFiles(juce::File::findFiles, false)) out.add(f.getFileName());
    out.sort(false);
    return out.joinIntoString(", ");
}

// The preset file's tree (invalid if it is none).
juce::ValueTree read(const juce::File& file) {
    const auto xml = juce::XmlDocument::parse(file);
    return xml != nullptr ? juce::ValueTree::fromXml(*xml) : juce::ValueTree();
}

// With a dump folder: what the run made so far, in dump/<step>/ (the presets folder's files, and
// the states and exports given), for comparing one build's run with another's.
struct Dump {
    juce::File dir;
    void save(const juce::String& step, const juce::File& presets,
              const std::vector<std::pair<juce::String, juce::String>>& texts) const {
        if (dir == juce::File()) return;
        const auto to = dir.getChildFile(step);
        to.createDirectory();
        for (const auto& f : presets.findChildFiles(juce::File::findFiles, false))
            f.copyFileTo(to.getChildFile(f.getFileName()));
        for (const auto& [name, text] : texts) to.getChildFile(name).replaceWithText(text);
    }
};

}  // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // no presets of yours yet
#if JUCE_LINUX
    // The bin: gio's in XDG_DATA_HOME, for files on the home folder's file system.
    const auto home = sandbox.folder.getChildFile("home"), bin = sandbox.folder.getChildFile("data");
    home.createDirectory();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv("XDG_DATA_HOME", bin.getFullPathName().toRawUTF8(), 1);
#endif
    const Dump dump{argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File()};
    if (dump.dir != juce::File()) dump.dir.createDirectory();
    const auto elsewhere = sandbox.folder.getChildFile("elsewhere");  // exports, files to import
    elsewhere.createDirectory();

    std::printf("Factory presets and the controls that move while playing:\n");
    Lab lab;
    auto& presets = lab.presets();
    const auto folder = presets.folder();
    check(names(presets) == "Clean, Dirty",
          "the list: the lab's factory presets, in its order (" + names(presets) + ")");
    lab.set(params::id::drive, 6.0f);
    lab.set(params::id::source, 2.0f);
    lab.set(kTone, 0.7f);
    presets.load(*presets.find("Dirty", false));
    check(lab.modelId() == "beta" && near(lab.value(kTone), 0.9) && near(lab.value(params::id::output), -3.0),
          "a factory preset sets its model and its values: " + lab.modelId() + ", tone " +
              juce::String(lab.value(kTone)) + ", output " + juce::String(lab.value(params::id::output)));
    check(near(lab.value(params::id::drive), 6.0) && near(lab.value(params::id::source), 2.0),
          "and keeps the player's SOURCE and DRIVE");
    presets.load(*presets.find("Clean", false));
    check(lab.modelId() == "alpha" && near(lab.value(params::id::output), lab.defaultOf(params::id::output)),
          "what a factory preset leaves out is at its default (output " +
              juce::String(lab.value(params::id::output)) + ")");
    check(describe(presets.slots().slot(presets.slots().active())) == "Clean, alpha", "slot A plays it: " + describe(presets.slots().slot(0)));
    lab.set(params::id::pedal, 0.1f);
    check(!presets.slots().slot(0).edited, "moving the wah's pedal is no edit");
    lab.set(kTone, 0.4f);
    check(presets.slots().slot(0).edited, "turning a knob is: " + describe(presets.slots().slot(0)));
    lab.set(kTone, 0.2f);
    check(!presets.slots().slot(0).edited, "and turning it back is none");
    lab.set(kTone, 0.2005f);
    check(!presets.slots().slot(0).edited, "nor is a knob a hair off the preset's");
    lab.set(params::id::drive, -6.0f);
    check(!presets.slots().slot(0).edited, "nor is DRIVE, which a preset without the input leaves alone");

    std::printf("Guts values and saving:\n");
    presets.load(*presets.find("Dirty", false));
    lab.setGuts("beta", "c1", 2.2e-6);
    check(presets.slots().slot(0).edited, "a changed Guts value is an edit");
    auto r = presets.saveAsNew("Mine", false);
    check(r.wasOk() && folder.getChildFile("Mine.preset").existsAsFile(), "save as new: " + files(folder));
    check(describe(presets.slots().slot(0)) == "Mine (yours), beta" && !presets.canSave(),
          "the slot plays it, unedited: " + describe(presets.slots().slot(0)));
    const auto mine = read(folder.getChildFile("Mine.preset"));
    const auto saved = mine.getChildWithName("guts").getChildWithName("beta");
    check(mine["name"].toString() == "Mine" && !(bool)mine["input"] && saved["c1"].toString() == "2.2e-06" &&
              !mine.getChildWithName("params").hasProperty(params::id::drive),
          "the file: its name, no input, the Guts value to six digits (" + saved["c1"].toString() + ")");
    lab.setGuts("alpha", "r1", 1500.0);
    presets.load(*presets.find("Clean", false));
    check(lab.modelId() == "alpha" && !lab.gutsNode("alpha").isValid() && near(lab.gutsNode("beta")["c1"], 2.2e-6),
          "a factory preset holds no Guts values: its model's own play, and the other models' stay");
    lab.setGuts("alpha", "r1", 1500.0);
    r = presets.saveAsNew("Alpha", true);
    const auto alpha = read(folder.getChildFile("Alpha.preset"));
    const auto alphaGuts = alpha.getChildWithName("guts").getChildWithName("alpha");
    check(r.wasOk() && (bool)alpha["input"] && alpha.getChildWithName("params").hasProperty(params::id::drive) &&
              alphaGuts["r1"].toString() == "1500" && alphaGuts["gain"].toString() == "50",
          "save as new with the input: the file holds it, and every Guts value, the model's own too (gain " +
              alphaGuts["gain"].toString() + ")");
    lab.set(params::id::drive, 3.0f);
    presets.load(*presets.find("Mine", true));
    check(lab.modelId() == "beta" && near(lab.gutsNode("beta")["c1"], 2.2e-6) && near(lab.value(kTone), 0.9) &&
              near(lab.value(params::id::drive), 3.0),
          "loading yours: its model, values and Guts values, and DRIVE stays");
    presets.load(*presets.find("Alpha", true));
    check(near(lab.value(params::id::drive), -6.0), "a preset saved with the input sets DRIVE (" +
                                                        juce::String(lab.value(params::id::drive)) + ")");
    presets.load(*presets.find("Mine", true));
    const int restores = lab.restores;
    presets.load(*presets.find("Dirty", false));
    check(!lab.gutsNode("beta").isValid() && lab.restores == restores + 1,
          "the same model with other Guts values: the state holds none, and the circuit is rebuilt");
    presets.load(*presets.find("Mine", true));
    lab.set(kTone, 0.6f);
    const bool couldSave = presets.canSave();
    r = presets.save();
    const auto tone = read(folder.getChildFile("Mine.preset")).getChildWithName("params")[kTone].toString();
    check(couldSave && r.wasOk() && !presets.slots().slot(0).edited && tone == "0.6",
          "save: over yours (tone " + tone + "), the slot unedited");
    r = presets.saveAsNew("Mine", false);
    check(r.wasOk() && files(folder) == "Alpha.preset, Mine.preset",
          "save as new with a name you have: over that one (" + files(folder) + ")");
    const bool legal = presets.saveAsNew("a/b", false).wasOk() && presets.saveAsNew("a:b", false).wasOk();
    check(legal && files(folder) == "Alpha.preset, Mine.preset, ab.preset, ab2.preset" &&
              names(presets).contains("a:b*"),
          "names a file can't have: " + files(folder));
    check(presets.saveAsNew("  ", false).failed(), "a preset needs a name");
    dump.save("1-saved", folder, {{"state.xml", lab.stateXml()}});

    std::printf("Import and export:\n");
    presets.load(*presets.find("Mine", true));
    const auto out = elsewhere.getChildFile("Out.preset");
    r = presets.exportCurrent(out);
    check(r.wasOk() && read(out)["name"].toString() == "Mine", "export what plays");
    check(presets.freeName("Mine") == "Mine 2" && presets.freeName("Clean") == "Clean" &&
              presets.freeName("") == "Preset",
          "a free name: " + presets.freeName("Mine") + ", " + presets.freeName("Clean") + ", " + presets.freeName(""));
    int n = 0;
    r = presets.importFiles({out, out}, n);
    check(r.wasOk() && n == 2 && names(presets).contains("Mine*, Mine 2*, Mine 3*"),
          "importing a name you have numbers it on: " + names(presets));
    const auto zip = elsewhere.getChildFile("yours.zip");
    r = presets.exportYours(zip);
    check(r.wasOk() && juce::ZipFile(zip).getNumEntries() == 6, "export yours, as a zip");
    r = presets.importFiles({zip}, n);
    check(r.wasOk() && n == 6 && names(presets).contains("Mine 4*, Mine 5*, Mine 6*"),
          "and import it again: " + names(presets));
    const auto junk = elsewhere.getChildFile("junk.preset"), other = elsewhere.getChildFile("other.preset"),
               gone = elsewhere.getChildFile("gone.preset");
    junk.replaceWithText("not xml");
    auto foreign = read(out);
    foreign.setProperty("lab", "OtherLab", nullptr);
    other.replaceWithText(foreign.toXmlString());
    foreign.setProperty("lab", lab.getName(), nullptr);
    foreign.setProperty("model", "gamma", nullptr);
    gone.replaceWithText(foreign.toXmlString());
    r = presets.importFiles({junk, other, gone, out}, n);
    check(r.failed() && n == 1 && r.getErrorMessage() == "junk.preset is not a preset (and 2 more)",
          "what is no preset is left out: " + r.getErrorMessage());
    const auto otherLab = presets.importFiles({other}, n).getErrorMessage(),
               noModel = presets.importFiles({gone}, n).getErrorMessage();
    check(otherLab == "other.preset is a preset for OtherLab" &&
              noModel == "gone.preset is its model is not in this version",
          "a preset for another lab, or a model this version hasn't: " + otherLab + "; " + noModel);
    dump.save("2-imported", folder, {{"out.preset", out.loadFileAsString()}});

    std::printf("A/B slots: renaming, a project reloaded, deleting:\n");
    presets.load(*presets.find("Mine", true));
    presets.slots().copyToOther();
    check(describe(presets.slots().slot(1)) == "Mine (yours), beta",
          "copy to the other slot: B is " + describe(presets.slots().slot(1)));
    r = presets.rename("Yours");
    check(r.wasOk() && describe(presets.slots().slot(0)) == "Yours (yours), beta" &&
              describe(presets.slots().slot(1)) == "Yours (yours), beta" && !folder.getChildFile("Mine.preset").exists() &&
              folder.getChildFile("Yours.preset").existsAsFile(),
          "rename: the file, and both slots follow");
    check(presets.rename("Alpha").failed(), "not to a name you have");
    lab.set(kTone, 0.1f);
    presets.slots().select(1);
    check(presets.slots().active() == 1 && near(lab.value(kTone), 0.6) && describe(presets.slots().slot(1)) == "Yours (yours), beta" &&
              describe(presets.slots().slot(0)) == "Yours (yours), beta, edited",
          "B plays its sound; A keeps the edit: " + describe(presets.slots().slot(0)));
    juce::MemoryBlock state;
    lab.getStateInformation(state);
    Lab reloaded;
    reloaded.setStateInformation(state.getData(), (int)state.getSize());
    auto& again = reloaded.presets();
    check(again.slots().active() == 1 && describe(again.slots().slot(0)) == describe(presets.slots().slot(0)) &&
              describe(again.slots().slot(1)) == describe(presets.slots().slot(1)) && near(reloaded.value(kTone), 0.6),
          "a project reloaded has both slots: A " + describe(again.slots().slot(0)) + "; B " + describe(again.slots().slot(1)));
    again.slots().select(0);
    check(near(reloaded.value(kTone), 0.1) && describe(again.slots().slot(0)) == "Yours (yours), beta, edited",
          "and A's edit plays when chosen");
    dump.save("3-slots", folder, {{"state.xml", lab.stateXml()}, {"reloaded.xml", reloaded.stateXml()}});
#if JUCE_LINUX
    r = presets.remove();
    check(r.wasOk() && !folder.getChildFile("Yours.preset").exists() &&
              bin.getChildFile("Trash/files/Yours.preset").existsAsFile() && presets.find("Yours", true) == nullptr,
          "delete: to the bin (" + files(bin.getChildFile("Trash/files")) + ")" +
              (r.failed() ? ": " + r.getErrorMessage() : juce::String()));
    check(near(lab.value(kTone), 0.6) && describe(presets.slots().slot(1)) == "Yours (yours), beta, edited" &&
              describe(presets.slots().slot(0)) == "Yours (yours), beta, edited" && !presets.canSave(),
          "what played stays, unsaved, in both slots: " + describe(presets.slots().slot(1)));
    check(presets.remove().failed(), "deleting it again: there is nothing to delete");
    dump.save("4-deleted", folder, {{"state.xml", lab.stateXml()}});
#else
    std::printf("  (deleting is checked on Linux only: elsewhere it would fill your bin)\n");
#endif
    presets.load(*presets.find("Dirty", false));
    check(presets.remove().failed() && presets.rename("X").failed(), "factory presets can't be deleted or renamed");
    return tools::finish();
}
