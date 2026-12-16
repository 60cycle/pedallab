// What every lab's plugintest does with the built VST3 or LV2: load it the way a host does, find its
// parameters by name, read and write the state it saves, measure a tone in what it plays, and
// count the checks that failed.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <memory>
#include <numbers>
#include <optional>

#include "Sandbox.h"

namespace plugintest {

inline constexpr double kPi = std::numbers::pi;

inline int failures = 0;

inline void check(bool ok, const juce::String& what) {
    std::printf("  [%s] %s\n", ok ? "pass" : "FAIL", what.toRawUTF8());
    if (!ok) ++failures;
}

// "All checks passed." or how many failed; the exit code.
inline int finish() {
    std::printf(failures == 0 ? "All checks passed.\n" : "%d check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}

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

// The editor opens (if there is a display to open it on).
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

// Level (dB) of a sine at freq in a signal, over whole periods at the end of the buffer.
inline double toneLevelDb(const float* y, int n, double freq, double fs) {
    const double periods = std::max(1.0, std::floor(0.25 * freq));  // ~0.25 s of whole periods
    const int len = std::min(n, (int)std::lround(periods * fs / freq));
    std::complex<double> acc = 0;
    for (int k = n - len; k < n; ++k) acc += (double)y[k] * std::polar(1.0, -2.0 * kPi * freq * k / fs);
    return 20.0 * std::log10(2.0 * std::abs(acc) / len);
}

}  // namespace plugintest
