// What every lab's plugintest does with the built VST3: load it the way a host does, find its
// parameters by name, read and write the state it saves, measure a tone in what it plays, and
// count the checks that failed.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <optional>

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

// The plugin in a VST3 bundle, as a host finds it (check: the bundle holds one plugin). Outlives
// the instances it makes.
class Host {
public:
    explicit Host(const char* path) {
        formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
        juce::OwnedArray<juce::PluginDescription> found;
        juce::VST3PluginFormat().findAllTypesForFile(found, juce::File(juce::String(path)).getFullPathName());
        std::printf("Loading %s\n", path);
        check(found.size() == 1, "VST3 bundle contains one plugin");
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

// The plugin's own state XML inside a JUCE VST3 host's state (a "VST3PluginState" element
// holding the plugin's component state, base64-encoded).
inline std::unique_ptr<juce::XmlElement> pluginStateXml(juce::AudioPluginInstance& p) {
    juce::MemoryBlock st;
    p.getStateInformation(st);
    auto head = juce::AudioProcessor::getXmlFromBinary(st.getData(), (int)st.getSize());
    auto* comp = head ? head->getChildByName("IComponent") : nullptr;
    if (comp == nullptr) return nullptr;
    juce::MemoryBlock inner;
    if (!inner.fromBase64Encoding(comp->getAllSubText())) return nullptr;
    return juce::AudioProcessor::getXmlFromBinary(inner.getData(), (int)inner.getSize());
}

inline void setPluginStateXml(juce::AudioPluginInstance& p, const juce::XmlElement& xml) {
    juce::MemoryBlock inner, outer;
    juce::AudioProcessor::copyXmlToBinary(xml, inner);
    juce::XmlElement head("VST3PluginState");
    head.createNewChildElement("IComponent")->addTextElement(inner.toBase64Encoding());
    juce::AudioProcessor::copyXmlToBinary(head, outer);
    p.setStateInformation(outer.getData(), (int)outer.getSize());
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
