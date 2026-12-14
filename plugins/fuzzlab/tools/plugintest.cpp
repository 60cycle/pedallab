// Loads the built VST3 the way a host does and checks it end to end.
//
//   fuzzplugintest "<path>/FuzzLab.vst3"
//
// Exit code 0 when every check passes.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <optional>
#include <vector>

#include "Fuzz.h"
#include "models/Models.h"

namespace {
constexpr double kPi = std::numbers::pi;
int failures = 0;

void check(bool ok, const juce::String& what) {
    std::printf("  [%s] %s\n", ok ? "pass" : "FAIL", what.toRawUTF8());
    if (!ok) ++failures;
}

juce::AudioProcessorParameter* param(juce::AudioPluginInstance& p, const juce::String& name) {
    for (auto* prm : p.getParameters())
        if (prm->getName(64) == name) return prm;
    return nullptr;
}

void set(juce::AudioPluginInstance& p, const juce::String& name, float normalised) {
    if (auto* prm = param(p, name)) prm->setValueNotifyingHost(normalised);
}

// The plugin's own state XML inside a JUCE VST3 host's state (a "VST3PluginState" element
// holding the plugin's component state, base64-encoded).
std::unique_ptr<juce::XmlElement> pluginStateXml(juce::AudioPluginInstance& p) {
    juce::MemoryBlock st;
    p.getStateInformation(st);
    auto head = juce::AudioProcessor::getXmlFromBinary(st.getData(), (int)st.getSize());
    auto* comp = head ? head->getChildByName("IComponent") : nullptr;
    if (comp == nullptr) return nullptr;
    juce::MemoryBlock inner;
    if (!inner.fromBase64Encoding(comp->getAllSubText())) return nullptr;
    return juce::AudioProcessor::getXmlFromBinary(inner.getData(), (int)inner.getSize());
}

void setPluginStateXml(juce::AudioPluginInstance& p, const juce::XmlElement& xml) {
    juce::MemoryBlock inner, outer;
    juce::AudioProcessor::copyXmlToBinary(xml, inner);
    juce::XmlElement head("VST3PluginState");
    head.createNewChildElement("IComponent")->addTextElement(inner.toBase64Encoding());
    juce::AudioProcessor::copyXmlToBinary(head, outer);
    p.setStateInformation(outer.getData(), (int)outer.getSize());
}

// Chooses a model through the saved state, the way a host restores a project; returns the
// model id the plugin then saves.
juce::String withModel(juce::AudioPluginInstance& p, const char* id) {
    auto xml = pluginStateXml(p);
    if (xml == nullptr) return "(no state)";
    xml->setAttribute("model", id);
    setPluginStateXml(p, *xml);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    xml = pluginStateXml(p);
    return xml ? xml->getStringAttribute("model") : juce::String("(no state)");
}

// Level (dB) of a sine at freq in a signal, over whole periods at the end of the buffer.
double toneLevelDb(const float* y, int n, double freq, double fs) {
    const double periods = std::max(1.0, std::floor(0.25 * freq));  // ~0.25 s of whole periods
    const int len = std::min(n, (int)std::lround(periods * fs / freq));
    std::complex<double> acc = 0;
    for (int k = n - len; k < n; ++k) acc += (double)y[k] * std::polar(1.0, -2.0 * kPi * freq * k / fs);
    return 20.0 * std::log10(2.0 * std::abs(acc) / len);
}

// Renders a sine through the plugin (both channels); returns channel 0.
juce::AudioBuffer<float> render(juce::AudioPluginInstance& p, double fs, int block, double freq, double amp,
                                double seconds) {
    const int n = (int)(seconds * fs);
    juce::AudioBuffer<float> all(2, n);
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < n; ++k) all.setSample(c, k, (float)(amp * std::sin(2.0 * kPi * freq * k / fs)));
    juce::MidiBuffer midi;
    for (int pos = 0; pos < n; pos += block) {
        const int len = std::min(block, n - pos);
        juce::AudioBuffer<float> view(all.getArrayOfWritePointers(), 2, pos, len);
        p.processBlock(view, midi);
    }
    return all;
}

void prepare(juce::AudioPluginInstance& p, double fs, int block) {
    p.setPlayConfigDetails(2, 2, fs, block);
    p.prepareToPlay(fs, block);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: fuzzplugintest <plugin.vst3>\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::AudioPluginFormatManager formats;
    formats.addFormat(std::make_unique<juce::VST3PluginFormat>());

    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile(found, juce::File(juce::String(argv[1])).getFullPathName());
    std::printf("Loading %s\n", argv[1]);
    check(found.size() == 1, "VST3 bundle contains one plugin");
    if (found.isEmpty()) return 1;
    juce::String err;
    auto plugin = formats.createPluginInstance(*found[0], 48000.0, 512, err);
    check(plugin != nullptr, "instantiates" + (err.isEmpty() ? juce::String() : ": " + err));
    if (!plugin) return 1;

    std::printf("Parameters:\n");
    for (auto* prm : plugin->getParameters())
        if (!prm->getName(32).startsWith("MIDI CC"))
            std::printf("    %-14s = %s\n", prm->getName(32).toRawUTF8(), prm->getCurrentValueAsText().toRawUTF8());
    for (auto name : {"Volume", "Fuzz", "Tone", "Guitar volume", "Source", "Drive", "Output", "Quality", "Fuzz on"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);

    // 1. Robustness and CPU across rates and block sizes, the knobs automated every block.
    std::printf("Rendering with the knobs moving (single coil, quality high):\n");
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        for (int block : {37, 512}) {
            prepare(*plugin, fs, block);
            const int n = (int)(3.0 * fs);
            juce::AudioBuffer<float> buf(2, block);
            juce::MidiBuffer midi;
            double peak = 0.0, cpu = 0.0;
            bool finite = true;
            for (int pos = 0; pos < n; pos += block) {
                set(*plugin, "Fuzz", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.7 * pos / fs)));
                set(*plugin, "Guitar volume", (float)(0.6 + 0.4 * std::sin(2.0 * kPi * 1.1 * pos / fs)));
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < block; ++k)
                        buf.setSample(c, k, (float)(0.25 * std::sin(2.0 * kPi * 196.0 * (pos + k) / fs +
                                                            (block == 37 ? 0.7 * c : 0.0))));
                const auto t0 = std::chrono::steady_clock::now();
                plugin->processBlock(buf, midi);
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
                                          plugin->getLatencySamples(), 100.0 * cpu / 3.0));
            plugin->releaseResources();
        }
    }
    set(*plugin, "Fuzz", 1.0f);
    set(*plugin, "Guitar volume", 1.0f);

    // 2. Every model, chosen through the saved state, plays its engine: a quiet tone with the
    // guitar turned down, where the circuits are nearly linear, at the same level as the
    // engine at the circuit's rate. An unknown id falls back to the first model.
    std::printf("Every model through the plugin (state restore; single coil, guitar 0.3):\n");
    {
        const std::array<double, fuzz::kMaxKnobs> rot{0.7, 1.0, 0.5};
        const std::array<const char*, fuzz::kMaxKnobs> names{"Volume", "Fuzz", "Tone"};
        const double amp = 0.003, f = 440.0;
        auto pluginTone = [&] {
            for (size_t i = 0; i < rot.size(); ++i) set(*plugin, names[i], (float)rot[i]);
            set(*plugin, "Guitar volume", 0.3f);
            prepare(*plugin, 48000.0, 256);
            const auto out = render(*plugin, 48000.0, 256, f, amp, 1.5);
            plugin->releaseResources();
            return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - plugin->getLatencySamples(), f, 48000.0);
        };
        auto engineTone = [&](const fuzz::FuzzModel& m, std::optional<fuzz::PartValues> parts = std::nullopt) {
            fuzz::Fuzz e;
            e.setPositions(fuzz::positionsFor(m, rot, 0.3));
            e.prepare(m, 192000.0, {.source = pedal::Source::SingleCoil, .parts = parts});
            const int n = (int)(1.5 * 192000.0);
            std::vector<float> y((size_t)n);
            for (int k = 0; k < n; ++k) y[(size_t)k] = (float)e.process(amp * std::sin(2.0 * kPi * f * k / 192000.0));
            return toneLevelDb(y.data(), n, f, 192000.0) + m.levelTrimDb;
        };
        for (const fuzz::FuzzModel* m : fuzz::models::all()) {
            const juce::String saved = withModel(*plugin, m->id);
            const double got = pluginTone(), want = engineTone(*m);
            check(saved == m->id && std::abs(got - want) < 0.5,
                  juce::String(m->id).paddedRight(' ', 15) +
                      juce::String::formatted("%.2f dB, engine %.2f dB", got, want));
        }
        withModel(*plugin, "no-such-model");
        const double got = pluginTone(), want = engineTone(*fuzz::models::all()[0]);
        check(std::abs(got - want) < 0.5,
              juce::String::formatted("unknown model id falls back to the first model (%.2f dB)", got));

        // The Guts panel's part values, restored with the project: the plugin plays the engine
        // built with them, and they move the sound.
        auto devCheck = [&](const fuzz::FuzzModel& m, const std::vector<std::pair<int, double>>& changes,
                            const char* what) {
            withModel(*plugin, m.id);
            auto xml = pluginStateXml(*plugin);
            if (xml == nullptr) return check(false, juce::String("Guts values: ") + what + " (no state)");
            xml->deleteAllChildElementsWithTagName("dev");
            auto* node = xml->createNewChildElement("dev")->createNewChildElement(m.id);
            fuzz::PartValues parts = m.defaultParts();
            for (const auto& [i, v] : changes) {
                node->setAttribute("part" + juce::String(i), v);
                parts[(size_t)i] = v;
            }
            setPluginStateXml(*plugin, *xml);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            xml = pluginStateXml(*plugin);
            const auto* back = xml ? xml->getChildByName("dev") : nullptr;
            const bool kept = back != nullptr && back->getChildByName(m.id) != nullptr;
            const double tuned = pluginTone(), want = engineTone(m, parts), stock = engineTone(m);
            check(kept && std::abs(tuned - want) < 0.5 && std::abs(tuned - stock) > 1.0,
                  juce::String::formatted("Guts values: %s  %.2f dB (engine %.2f, stock %.2f)", what, tuned, want, stock));
            xml->deleteAllChildElementsWithTagName("dev");
            setPluginStateXml(*plugin, *xml);
        };
        devCheck(fuzz::models::fuzzfaceGe, {{0, 150.0}, {3, 5.0}}, "fuzzface_ge Q1 gain 150, Q2 leakage 5 uA");
        devCheck(fuzz::models::bigMuff, {{1, 15e3}}, "bigmuff collector loads 15k");
        withModel(*plugin, fuzz::models::all()[0]->id);
        set(*plugin, "Guitar volume", 1.0f);
    }

    // 3. Fuzz off: the dry signal, delayed by the oversampling's latency.
    {
        set(*plugin, "Fuzz on", 0.0f);
        prepare(*plugin, 48000.0, 256);
        const auto out = render(*plugin, 48000.0, 256, 440.0, 0.25, 0.5);
        const int lat = plugin->getLatencySamples();
        double maxErr = 0.0;
        for (int k = 24000; k < out.getNumSamples(); ++k)
            maxErr = std::max(maxErr, std::abs(out.getSample(0, k) - 0.25 * std::sin(2.0 * kPi * 440.0 * (k - lat) / 48000.0)));
        check(maxErr < 1e-4, juce::String::formatted("fuzz off passes the dry signal (max error %.1e)", maxErr));
        set(*plugin, "Fuzz on", 1.0f);
        plugin->releaseResources();
    }

    // 4. Editor opens (needs a display).
    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr) {
        std::unique_ptr<juce::AudioProcessorEditor> ed(plugin->createEditorAndMakeActive());
        check(ed != nullptr && ed->getWidth() > 100, "editor opens");
    } else {
        std::printf("  [skip] editor (no display)\n");
    }

    plugin.reset();
    std::printf(failures == 0 ? "All checks passed.\n" : "%d check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}
