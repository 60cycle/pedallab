// What every lab's plugintest does with the built VST3 or LV2: load it the way a host does, find its
// parameters by name, read and write the state it saves, play it, measure a tone in what it
// plays, and count the checks that failed (Checks.h). Then the checks every lab makes, each given
// what is the lab's own (its parameters, models and engine), and those every lab with an
// expression pedal makes.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "Checks.h"
#include "Sandbox.h"

namespace plugintest {

inline constexpr double kPi = std::numbers::pi;

using tools::check;
using tools::finish;

// The plugin in a VST3 or (on Linux) LV2 bundle, as a host finds it (check: the bundle holds one
// plugin). Outlives the instances it makes.
class Host {
public:
    explicit Host(const char* path) {
        const juce::File bundle{juce::String(path)};
#if JUCE_PLUGINHOST_LV2
        if (bundle.hasFileExtension("lv2")) formats.addFormat(std::make_unique<juce::LV2PluginFormat>());
#endif
        if (formats.getNumFormats() == 0) formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
        auto& format = *formats.getFormat(0);
        juce::OwnedArray<juce::PluginDescription> found;
        format.findAllTypesForFile(found, bundle.getFullPathName());
        std::printf("Loading %s\n", path);
        check(found.size() == 1, format.getName() + " bundle contains one plugin");
        if (found.isEmpty()) return;
        description = *found[0];
        std::printf("  %s by %s, category %s\n", description->name.toRawUTF8(),
                    description->manufacturerName.toRawUTF8(), description->category.toRawUTF8());
    }

    // An instance at 48 kHz (check: it instantiates); nullptr if not.
    std::unique_ptr<juce::AudioPluginInstance> load() {
        juce::String err;
        auto plugin = description ? formats.createPluginInstance(*description, 48000.0, 512, err) : nullptr;
        if (description) check(plugin != nullptr, "instantiates" + (err.isEmpty() ? juce::String() : ": " + err));
        return plugin;
    }
    // Another instance, fresh, at this rate and block size.
    std::unique_ptr<juce::AudioPluginInstance> create(double fs, int block) {
        juce::String err;
        return formats.createPluginInstance(*description, fs, block, err);
    }

private:
    juce::AudioPluginFormatManager formats;
    std::optional<juce::PluginDescription> description;
};

// Every model's parts have keys, what their values are saved by: each a valid XML name, and its
// own in its model.
template <typename Models>
void checkPartKeys(const Models& models) {
    juce::StringArray bad;
    for (const auto* m : models) {
        juce::StringArray keys;
        for (int i = 0; i < m->numParts(); ++i) {
            const auto* key = m->parts[(size_t)i].key;
            if (key == nullptr || !juce::XmlElement::isValidXmlName(key) || keys.contains(key))
                bad.add(juce::String(m->id) + " part " + juce::String(i));
            else keys.add(key);
        }
    }
    check(bad.isEmpty(),
          "every part has a key of its own" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString(", ")));
}

// The editor opens (if there is a display to open it on).
inline void checkEditor(juce::AudioPluginInstance& p) {
    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr) {
        std::printf("  [skip] editor (no display)\n");
        return;
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditorAndMakeActive());
    check(ed != nullptr && ed->getWidth() > 100, "editor opens");
}

inline juce::AudioProcessorParameter* param(juce::AudioPluginInstance& p, const juce::String& name) {
    for (auto* prm : p.getParameters())
        if (prm->getName(64) == name) return prm;
    return nullptr;
}

// Sets a parameter, 0..1.
inline void set(juce::AudioPluginInstance& p, const juce::String& name, float normalised) {
    if (auto* prm = param(p, name)) prm->setValueNotifyingHost(normalised);
}

// Sets a parameter from text in the plugin's own units ("6", "Envelope", "On"; an LV2 host takes
// a toggle's label, not "1").
inline void setText(juce::AudioPluginInstance& p, const juce::String& name, const juce::String& text) {
    if (auto* prm = param(p, name)) prm->setValueNotifyingHost(prm->getValueForText(text));
}

// The plugin's own state, base64-encoded, inside the state a JUCE host keeps for it: for a VST3
// the "IComponent" of a "VST3PluginState" element, for an LV2 the StateString literal of a Turtle
// preset.
inline bool isLv2(juce::AudioPluginInstance& p) { return p.getPluginDescription().pluginFormatName == "LV2"; }

inline constexpr const char* kLv2StateString = ":StateString> \"";

inline juce::String pluginStateBase64(juce::AudioPluginInstance& p) {
    juce::MemoryBlock st;
    p.getStateInformation(st);
    if (isLv2(p))
        return st.toString().fromFirstOccurrenceOf(kLv2StateString, false, false).upToFirstOccurrenceOf("\"", false, false);
    auto head = juce::AudioProcessor::getXmlFromBinary(st.getData(), (int)st.getSize());
    auto* comp = head ? head->getChildByName("IComponent") : nullptr;
    return comp ? comp->getAllSubText() : juce::String();
}

inline void setPluginStateBase64(juce::AudioPluginInstance& p, const juce::String& base64) {
    if (isLv2(p)) {  // the host's current preset, with the plugin's state swapped
        juce::MemoryBlock st;
        p.getStateInformation(st);
        const auto text = st.toString();
        const int start = text.indexOf(kLv2StateString);
        if (start < 0) return;
        const int from = start + (int)std::strlen(kLv2StateString), to = text.indexOf(from, "\"");
        const auto state = text.replaceSection(from, to - from, base64);
        p.setStateInformation(state.toRawUTF8(), (int)state.getNumBytesAsUTF8());
        return;
    }
    juce::MemoryBlock outer;
    juce::XmlElement head("VST3PluginState");
    head.createNewChildElement("IComponent")->addTextElement(base64);
    juce::AudioProcessor::copyXmlToBinary(head, outer);
    p.setStateInformation(outer.getData(), (int)outer.getSize());
}

// The plugin's own state XML.
inline std::unique_ptr<juce::XmlElement> pluginStateXml(juce::AudioPluginInstance& p) {
    juce::MemoryBlock inner;
    if (!inner.fromBase64Encoding(pluginStateBase64(p))) return nullptr;
    return juce::AudioProcessor::getXmlFromBinary(inner.getData(), (int)inner.getSize());
}

inline void setPluginStateXml(juce::AudioPluginInstance& p, const juce::XmlElement& xml) {
    juce::MemoryBlock inner;
    juce::AudioProcessor::copyXmlToBinary(xml, inner);
    setPluginStateBase64(p, inner.toBase64Encoding());
}

// Chooses a model through the saved state, the way a host restores a project; returns the
// model id the plugin then saves.
inline juce::String withModel(juce::AudioPluginInstance& p, const char* id) {
    auto xml = pluginStateXml(p);
    if (xml == nullptr) return "(no state)";
    xml->setAttribute("model", id);
    setPluginStateXml(p, *xml);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    xml = pluginStateXml(p);
    return xml ? xml->getStringAttribute("model") : juce::String("(no state)");
}

// Stereo at this rate and block size, as a host sets the plugin up to play.
inline void prepare(juce::AudioPluginInstance& p, double fs, int block) {
    p.setPlayConfigDetails(2, 2, fs, block);
    p.prepareToPlay(fs, block);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
}

// Plays a sine through the plugin (both channels) in blocks, `firstBlockMidi` with the first;
// returns what it played.
inline juce::AudioBuffer<float> render(juce::AudioPluginInstance& p, double fs, int block, double freq, double amp,
                                       double seconds, const juce::MidiBuffer* firstBlockMidi = nullptr) {
    const int n = (int)(seconds * fs);
    juce::AudioBuffer<float> all(2, n);
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < n; ++k) all.setSample(c, k, (float)(amp * std::sin(2.0 * kPi * freq * k / fs)));
    juce::MidiBuffer empty;
    for (int pos = 0; pos < n; pos += block) {
        const int len = std::min(block, n - pos);
        juce::AudioBuffer<float> view(all.getArrayOfWritePointers(), 2, pos, len);
        juce::MidiBuffer midi = pos == 0 && firstBlockMidi != nullptr ? *firstBlockMidi : empty;
        p.processBlock(view, midi);
    }
    return all;
}

// Level (dB) of a sine at freq in a signal, over whole periods at the end of the buffer.
inline double toneLevelDb(const float* y, int n, double freq, double fs) {
    const double periods = std::max(1.0, std::floor(0.25 * freq));  // ~0.25 s of whole periods
    const int len = std::min(n, (int)std::lround(periods * fs / freq));
    std::complex<double> acc = 0;
    for (int k = n - len; k < n; ++k) acc += (double)y[k] * std::polar(1.0, -2.0 * kPi * freq * k / fs);
    return 20.0 * std::log10(2.0 * std::abs(acc) / len);
}

// ---- the checks every lab makes ----

// Robustness and CPU across rates and block sizes: `seconds` of a tone at each, `automate`
// moving the lab's controls before every block (`pos` samples in, at `fs`). At 37 samples the
// channels differ (true stereo), at 512 they are the same (mono in stereo).
inline void checkRendering(juce::AudioPluginInstance& p, double seconds,
                           const std::function<void(int pos, double fs)>& automate) {
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        for (int block : {37, 512}) {
            prepare(p, fs, block);
            const int n = (int)(seconds * fs);
            juce::AudioBuffer<float> buf(2, block);
            juce::MidiBuffer midi;
            double peak = 0.0, cpu = 0.0;
            bool finite = true;
            for (int pos = 0; pos < n; pos += block) {
                automate(pos, fs);
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < block; ++k)
                        buf.setSample(c, k, (float)(0.25 * std::sin(2.0 * kPi * 196.0 * (pos + k) / fs +
                                                            (block == 37 ? 0.7 * c : 0.0))));
                const auto t0 = std::chrono::steady_clock::now();
                p.processBlock(buf, midi);
                cpu += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < block; ++k) {
                        const float v = buf.getSample(c, k);
                        finite &= std::isfinite(v);
                        peak = std::max(peak, (double)std::abs(v));
                    }
            }
            check(finite && peak > 0.01 && peak < 8.0,
                  juce::String::formatted("%6.0f Hz, block %3d, %s: finite, peak %.2f, latency %d, CPU %.1f%% of a core",
                                          fs, block, block == 37 ? "true stereo  " : "mono in stereo", peak,
                                          p.getLatencySamples(), 100.0 * cpu / seconds));
            p.releaseResources();
        }
    }
}

// A computer whose guitar was matched (DriveMatch.h; written here as the plugin keeps it, in the
// run's own folder, Sandbox.h): a new instance starts with DRIVE bringing the guitar's peaks
// (-20 dBFS) to a vintage single coil's level (-3 dB re 1 V), +17 dB, and a project restored into
// it keeps its own DRIVE. Forgotten after. Audio plays between the steps, as in a host.
inline void checkDriveMatch(Host& host) {
    std::printf("DRIVE matched on this computer:\n");
    const auto file = juce::File(juce::SystemStats::getEnvironmentVariable("PEDALLAB_HOME", {}))
                          .getChildFile("DriveMatch.settings");
    {
        juce::PropertiesFile::Options options;
        options.storageFormat = juce::PropertiesFile::storeAsXML;
        juce::PropertiesFile settings(file, options);
        settings.setValue("loudestPlayingDbfs", "-20.0");
        settings.saveIfNeeded();
    }
    auto matched = host.create(48000.0, 256), project = host.create(48000.0, 256);
    if (matched == nullptr || project == nullptr) {
        check(false, "instantiates twice more");
        file.deleteFile();
        return;
    }
    auto play = [](juce::AudioPluginInstance& p) {
        render(p, 48000.0, 256, 1000.0, 0.01, 0.01);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    };
    auto driveDb = [](juce::AudioPluginInstance& p) {
        auto* prm = param(p, "Drive");
        return prm == nullptr ? -100.0f : prm->getText(prm->getValue(), 32).getFloatValue();
    };
    for (auto* p : {matched.get(), project.get()}) {
        prepare(*p, 48000.0, 256);
        play(*p);
    }
    const float fresh = driveDb(*matched);
    check(std::abs(fresh - 17.0f) < 0.05f,
          juce::String::formatted("a new instance starts matched: DRIVE %+.1f dB", fresh));
    setText(*project, "Drive", "5");
    play(*project);
    juce::MemoryBlock state;
    project->getStateInformation(state);
    matched->setStateInformation(state.getData(), (int)state.getSize());
    play(*matched);
    const float restored = driveDb(*matched);
    check(std::abs(restored - 5.0f) < 0.05f,
          juce::String::formatted("a project restored keeps its own DRIVE: %+.1f dB", restored));
    file.deleteFile();
}

// A block larger than the plugin was prepared for, as an LV2 host may send one (JUCE's VST3 wrapper
// refuses it): the plugin plays what an instance prepared for that size plays. Two fresh
// instances, prepared for 37 and 512 samples, get the same true-stereo tone in blocks of 512.
inline void checkOversizedBlocks(Host& host) {
    constexpr double fs = 48000.0;
    constexpr int block = 512, small = 37, n = 24000;  // 0.5 s
    std::printf("A block larger than prepared (an LV2 host may send one):\n");
    auto small37 = host.create(fs, small), full = host.create(fs, block);
    if (small37 == nullptr || full == nullptr) {
        check(false, "instantiates twice more");
        return;
    }
    if (!isLv2(*small37)) {
        std::printf("  [skip] VST3 refuses such a block\n");
        return;
    }
    auto play = [&](juce::AudioPluginInstance& p, int prepared) {
        p.setPlayConfigDetails(2, 2, fs, prepared);
        p.prepareToPlay(fs, prepared);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        juce::AudioBuffer<float> all(2, n);
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < n; ++k)
                all.setSample(c, k, (float)(0.1 * std::sin(2.0 * kPi * 220.0 * k / fs + 0.7 * c)));
        juce::MidiBuffer midi;
        for (int pos = 0; pos < n; pos += block) {
            juce::AudioBuffer<float> view(all.getArrayOfWritePointers(), 2, pos, std::min(block, n - pos));
            p.processBlock(view, midi);
        }
        p.releaseResources();
        return all;
    };
    const auto a = play(*small37, small), b = play(*full, block);
    double most = 0.0, peak = 0.0;
    bool finite = true;
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < n; ++k) {
            finite &= std::isfinite(a.getSample(c, k));
            most = std::max(most, (double)std::abs(a.getSample(c, k) - b.getSample(c, k)));
            peak = std::max(peak, (double)std::abs(b.getSample(c, k)));
        }
    check(finite && peak > 0.001 && most == 0.0,
          juce::String::formatted("blocks of %d, prepared for %d: the same as prepared for %d (largest difference %g)",
                                  block, small, block, most));
}

// The effect off by its footswitch (`on`, the parameter): the dry signal, delayed by the
// oversampling's latency. `what` names it ("fuzz off").
inline void checkDry(juce::AudioPluginInstance& p, const char* on, const char* what) {
    set(p, on, 0.0f);
    prepare(p, 48000.0, 256);
    const auto out = render(p, 48000.0, 256, 440.0, 0.25, 0.5);
    const int lat = p.getLatencySamples();
    double maxErr = 0.0;
    for (int k = out.getNumSamples() / 2; k < out.getNumSamples(); ++k)  // the second half
        maxErr = std::max(maxErr, std::abs(out.getSample(0, k) - 0.25 * std::sin(2.0 * kPi * 440.0 * (k - lat) / 48000.0)));
    check(maxErr < 1e-4, juce::String::formatted("%s passes the dry signal (max error %.1e)", what, maxErr));
    set(p, on, 1.0f);
    p.releaseResources();
}

// The Output knob: at -6 dB a tone comes out 6 dB quieter, whatever the circuit does to it (the
// level is after the circuit).
inline void checkOutputLevel(juce::AudioPluginInstance& p) {
    auto level = [&] {
        prepare(p, 48000.0, 256);
        const auto out = render(p, 48000.0, 256, 1000.0, 0.01, 1.0);
        p.releaseResources();
        return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - p.getLatencySamples(), 1000.0, 48000.0);
    };
    setText(p, "Output", "0");
    const double unity = level();
    setText(p, "Output", "-6");
    const double quieter = level();
    setText(p, "Output", "0");
    check(std::abs(quieter - unity + 6.0) < 0.05, juce::String::formatted("level -6 dB %+.2f dB", quieter - unity));
}

// Parameters by name, each with a value (0..1).
using ParameterValues = std::vector<std::pair<const char*, float>>;

// The state a host saves brings the parameters back: each of `saved` set in turn, the state
// taken, `changed` set, the state restored. Audio plays after every step, as in a host (an LV2 host
// passes parameter changes on with the audio, both ways). Returns the state.
inline juce::MemoryBlock checkStateRoundTrip(juce::AudioPluginInstance& p, const ParameterValues& saved,
                                             const ParameterValues& changed) {
    prepare(p, 48000.0, 256);
    auto play = [&] {
        render(p, 48000.0, 256, 1000.0, 0.01, 0.01);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    };
    for (const auto& [name, v] : saved) {
        set(p, name, v);
        play();
    }
    juce::MemoryBlock state;
    p.getStateInformation(state);
    for (const auto& [name, v] : changed) set(p, name, v);
    play();
    p.setStateInformation(state.getData(), (int)state.getSize());
    play();
    juce::StringArray wrong;
    for (const auto& [name, v] : saved)
        if (auto* prm = param(p, name); prm == nullptr || std::abs(prm->getValue() - v) > 1e-4f) wrong.add(name);
    check(wrong.isEmpty(), "state save and restore" + (wrong.isEmpty() ? juce::String() : ": not " + wrong.joinIntoString(", ")));
    return state;
}

// A model's Guts values by key: its parts' (or another value the lab saves with them).
using GutsValues = std::vector<std::pair<juce::String, double>>;

// Guts values restored with a project (the state's "guts" node, one model's values at a time):
// `values` for model `id`. True when the plugin then saves exactly `saved` for it: every key,
// each value as given.
inline bool restoreGuts(juce::AudioPluginInstance& p, const char* id, const GutsValues& values,
                        const GutsValues& saved) {
    auto xml = pluginStateXml(p);
    if (xml == nullptr) return false;
    xml->deleteAllChildElementsWithTagName("guts");
    auto* node = xml->createNewChildElement("guts")->createNewChildElement(id);
    for (const auto& [key, v] : values) node->setAttribute(key, v);
    setPluginStateXml(p, *xml);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    xml = pluginStateXml(p);
    const auto* guts = xml ? xml->getChildByName("guts") : nullptr;
    const auto* back = guts != nullptr ? guts->getChildByName(id) : nullptr;
    if (back == nullptr || back->getNumAttributes() != (int)saved.size()) return false;
    for (const auto& [key, v] : saved)
        if (!back->hasAttribute(key) || std::abs(back->getDoubleAttribute(key) - v) > 1e-9 * std::abs(v)) return false;
    return true;
}

// Back to the models' own values: no Guts values in the state.
inline void clearGuts(juce::AudioPluginInstance& p) {
    if (auto xml = pluginStateXml(p)) {
        xml->deleteAllChildElementsWithTagName("guts");
        setPluginStateXml(p, *xml);
    }
}

// The Guts panel's part values (by part index), restored with the project, in a lab that saves
// every part's value (PartTweaks): the project then saves each, the plugin plays the engine built
// with them (`pluginTone()` against `engineTone(parts)`, both in dB), and they move the sound
// (against `engineTone(std::nullopt)`, the model's own).
template <typename Model, typename PluginTone, typename EngineTone>
void checkGutsTone(juce::AudioPluginInstance& p, const Model& m, const std::vector<std::pair<int, double>>& changes,
                   const char* what, PluginTone pluginTone, EngineTone engineTone) {
    withModel(p, m.id);
    auto parts = m.defaultParts();
    GutsValues values, saved;
    for (const auto& [i, v] : changes) {
        values.emplace_back(m.parts[(size_t)i].key, v);
        parts[(size_t)i] = v;
    }
    for (int i = 0; i < m.numParts(); ++i) saved.emplace_back(m.parts[(size_t)i].key, parts[(size_t)i]);
    const bool kept = restoreGuts(p, m.id, values, saved);
    const double tuned = pluginTone(), want = engineTone(std::optional(parts)), stock = engineTone(std::nullopt);
    check(kept && std::abs(tuned - want) < 0.5 && std::abs(tuned - stock) > 1.0,
          juce::String::formatted("Guts values: %s  %.2f dB (engine %.2f, stock %.2f)", what, tuned, want, stock));
    clearGuts(p);
}

// ---- the checks every lab with an expression pedal makes ----

// Where a lab's expression pedal is, as the lab shows it: WahLab's wah by a tone's gain (dB),
// PhaseLab's speed by its Speed knob (the pedal is the knob).
struct PedalProbe {
    const char* pedal;  // the parameter the screen's pedal is ("Pedal", "Speed")
    const char* unit;   // what a reading is in (" dB", or "")
    double tolerance;   // readings this close are the same position
    // A fresh instance, set up as the lab's checks want it and prepared to play.
    std::function<void(juce::AudioPluginInstance&)> setUp;
    // Plays `seconds`, `midi` (if any) with the first block; the reading after.
    std::function<double(juce::AudioPluginInstance&, const juce::MidiBuffer* midi, double seconds)> play;
};

// How the pedal is found, calibrated and set up, against `heel` and `toe`, the readings at its
// ends. `p` has seen CC 11, the standard expression controller.
inline void checkExpressionPedal(Host& host, juce::AudioPluginInstance& p, const PedalProbe& probe, double heel,
                                 double toe) {
    const double tol = probe.tolerance;
    const char* unit = probe.unit;
    auto send = [&](juce::AudioPluginInstance& q, int channel, int cc, int value, double seconds) {
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(channel, cc, value), 0);
        return probe.play(q, &midi, seconds);
    };
    auto text = [](juce::AudioPluginInstance& q, const char* name) { return param(q, name)->getCurrentValueAsText(); };

    // Once CC 11 was seen, other controllers (a keyboard's mod wheel) don't take over.
    {
        for (int v : {10, 30, 50, 70, 90, 110}) send(p, 1, 1, v, 0.1);
        const double now = probe.play(p, nullptr, 1.0);
        check(std::abs(now - toe) < tol,
              juce::String::formatted("mod wheel (CC 1) ignored after CC 11: %.2f%s change", now - toe, unit));
    }

    // A cheap pedal on CC 7, channel 1, sending only 0..29 (a real user's pedal): picked up and
    // calibrated automatically on a fresh instance.
    {
        auto fresh = host.create(48000.0, 256);
        probe.setUp(*fresh);
        for (int v : {2, 10, 20, 29, 20, 7, 0, 7, 18, 29}) send(*fresh, 1, 7, v, 0.05);
        const double h = send(*fresh, 1, 7, 0, 1.0);
        const double t = send(*fresh, 1, 7, 29, 1.0);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        const auto cc = text(*fresh, "MIDI CC"), channel = text(*fresh, "MIDI channel");
        check(std::abs(h - heel) < tol && std::abs(t - toe) < tol && cc == "7" && channel == "1",
              juce::String::formatted("CC 7 pedal (0..29) auto-adopted: heel %+.2f%s (full heel %+.2f), "
                                      "toe %+.2f%s (full toe %+.2f); saved as CC %s, channel %s, range high %s",
                                      h, unit, heel, t, unit, toe, cc.toRawUTF8(), channel.toRawUTF8(),
                                      text(*fresh, "Pedal range high").toRawUTF8()));
        fresh->releaseResources();
    }

    // The same kind of pedal in another mode: CC 0 (bank select) on channel 11, 0..84. Adopted
    // too: a run of changing values is not a bank change.
    {
        auto fresh = host.create(48000.0, 256);
        probe.setUp(*fresh);
        for (int v : {20, 41, 59, 74, 84, 60, 22, 0, 41, 77, 84}) send(*fresh, 11, 0, v, 0.05);
        const double h = send(*fresh, 11, 0, 0, 1.0);
        const double t = send(*fresh, 11, 0, 84, 1.0);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        const auto cc = text(*fresh, "MIDI CC"), channel = text(*fresh, "MIDI channel");
        check(std::abs(h - heel) < tol && std::abs(t - toe) < tol && cc == "0" && channel == "11",
              juce::String::formatted("CC 0 pedal on channel 11 (0..84) auto-adopted: heel %+.2f%s, toe %+.2f%s; "
                                      "saved as CC %s, channel %s",
                                      h, unit, t, unit, cc.toRawUTF8(), channel.toRawUTF8()));
        fresh->releaseResources();
    }

    // A new instance starts automatic and connected, whatever another instance was set to: the
    // setup is the project's only (one pedal may drive several tracks, or each track its own). As
    // the host sees it, once the instance has played a moment.
    {
        auto setup = [&](juce::AudioPluginInstance& q) {
            juce::StringArray t;
            for (const auto* name : {"MIDI channel", "MIDI CC", "Pedal auto range", "Pedal range low",
                                     "Pedal range high", "Pedal invert", "Pedal connected"})
                t.add(text(q, name));
            return t.joinIntoString(", ");
        };
        auto first = host.create(48000.0, 256);
        probe.setUp(*first);
        send(*first, 3, 4, 64, 0.05);
        for (const auto& [name, value] : {std::pair{"Pedal auto range", 0.0f}, {"Pedal range low", 0.2f},
                                          {"Pedal range high", 0.8f}, {"Pedal invert", 1.0f},
                                          {"Pedal connected", 0.0f}})
            set(*first, name, value);
        auto second = host.create(48000.0, 256);
        probe.setUp(*second);
        probe.play(*second, nullptr, 0.05);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        const auto set1 = setup(*first), set2 = setup(*second);
        // MIDI channel and CC by value: an LV2 host may show a port's number, not the plugin's text
        const bool anyController = param(*second, "MIDI channel")->getValue() == 0.0f &&
                                   param(*second, "MIDI CC")->getValue() == 0.0f;
        check(anyController && text(*second, "Pedal auto range") == "On" && set2.endsWith("Off, On") && set1 != set2,
              "a new instance starts automatic and connected (" + set2 + "), not from another's setup (" + set1 +
                  ")");
        first->releaseResources();
        second->releaseResources();
    }

    // Disconnected (Pedal connected off), MIDI and Expression move nothing: with a pedal for each
    // lab, each moves only its own.
    {
        auto fresh = host.create(48000.0, 256);
        probe.setUp(*fresh);
        send(*fresh, 1, 11, 0, 1.0);
        set(*fresh, "Pedal connected", 0.0f);
        const double midi = send(*fresh, 1, 11, 127, 1.0);
        set(*fresh, "Expression", 1.0f);
        const double expression = probe.play(*fresh, nullptr, 1.0);
        set(*fresh, "Pedal connected", 1.0f);
        const double again = send(*fresh, 1, 11, 127, 1.0);
        check(std::abs(midi - heel) < tol && std::abs(expression - heel) < tol && std::abs(again - toe) < tol,
              juce::String::formatted("disconnected: CC 11 at toe %+.2f%s, Expression at toe %+.2f%s (heel %+.2f); "
                                      "connected again, CC 11 at toe %+.2f%s (toe %+.2f)",
                                      midi, unit, expression, unit, heel, again, unit, toe));
        fresh->releaseResources();
    }

    // The host's MIDI learn (Plectrify's): the same pedal arrives as value/127 on the Expression
    // parameter; auto range makes 0..29 sweep fully.
    {
        auto fresh = host.create(48000.0, 256);
        probe.setUp(*fresh);
        for (int v : {20, 17, 7, 0, 11, 21, 29, 19, 8}) {
            set(*fresh, "Expression", (float)v / 127.0f);
            probe.play(*fresh, nullptr, 0.05);
        }
        set(*fresh, "Expression", 0.0f);
        const double h = probe.play(*fresh, nullptr, 1.0);
        set(*fresh, "Expression", 29.0f / 127.0f);
        const double t = probe.play(*fresh, nullptr, 1.0);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(std::abs(h - heel) < tol && std::abs(t - toe) < tol,
              juce::String::formatted("Expression parameter at 0..29/127 (host MIDI learn): heel %+.2f%s (full %+.2f), "
                                      "toe %+.2f%s (full %+.2f), saved range high %s",
                                      h, unit, heel, t, unit, toe, text(*fresh, "Pedal range high").toRawUTF8()));
        fresh->releaseResources();
    }

    // A set range and invert apply to the Expression input: with a 20..80 % range, 80 % is full
    // toe; inverted, 20 % is. The screen's pedal stays unscaled.
    {
        set(p, probe.pedal, 1.0f);
        const double fullToe = probe.play(p, nullptr, 1.0);
        set(p, "Pedal auto range", 0.0f);
        set(p, "Pedal range low", 0.2f);
        set(p, "Pedal range high", 0.8f);
        set(p, "Expression", 0.8f);
        const double calibrated = probe.play(p, nullptr, 1.0);
        set(p, "Pedal invert", 1.0f);
        set(p, "Expression", 0.2f);
        const double inverted = probe.play(p, nullptr, 1.0);
        set(p, probe.pedal, 0.999f);
        set(p, probe.pedal, 1.0f);
        const double screen = probe.play(p, nullptr, 1.0);
        set(p, "Pedal invert", 0.0f);
        set(p, "Pedal auto range", 1.0f);
        set(p, "Pedal range low", 0.0f);
        set(p, "Pedal range high", 1.0f);
        check(std::abs(calibrated - fullToe) < tol && std::abs(inverted - fullToe) < tol &&
                  std::abs(screen - fullToe) < tol,
              juce::String::formatted("range: Expression 80 %% of 20..80 %% %.2f%s, inverted 20 %% %.2f%s, "
                                      "%s 100 %% unscaled %.2f%s, full toe %.2f%s",
                                      calibrated, unit, inverted, unit, probe.pedal, screen, unit, fullToe, unit));
    }
}

}  // namespace plugintest
