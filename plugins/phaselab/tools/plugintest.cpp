// Loads the built VST3 the way a host does and checks it end to end.
//
//   phaseplugintest "<path>/PhaseLab.vst3"
//
// Exit code 0 when every check passes.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "Phaser.h"
#include "PluginTest.h"
#include "models/Models.h"

using namespace plugintest;

namespace {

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
        std::fprintf(stderr, "usage: phaseplugintest <plugin.vst3>\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    Host host(argv[1]);
    auto plugin = host.load();
    if (!plugin) return 1;

    std::printf("Parameters:\n");
    for (auto* prm : plugin->getParameters())
        if (!prm->getName(32).startsWith("MIDI CC"))
            std::printf("    %-14s = %s\n", prm->getName(32).toRawUTF8(), prm->getCurrentValueAsText().toRawUTF8());
    for (auto name : {"Speed", "Depth", "Mode", "Source", "Drive", "Output", "Quality", "Phase on", "Expression",
                      "MIDI CC"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);

    // 1. Robustness and CPU across rates and block sizes, the speed automated every block and
    // the Mode switch flipped every second.
    std::printf("Rendering with the knobs moving (single coil, quality normal):\n");
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        for (int block : {37, 512}) {
            prepare(*plugin, fs, block);
            const int n = (int)(3.0 * fs);
            juce::AudioBuffer<float> buf(2, block);
            juce::MidiBuffer midi;
            double peak = 0.0, cpu = 0.0;
            bool finite = true;
            for (int pos = 0; pos < n; pos += block) {
                set(*plugin, "Speed", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.7 * pos / fs)));
                set(*plugin, "Mode", (pos / (int)fs) % 2 == 0 ? 0.0f : 1.0f);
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
    set(*plugin, "Speed", 0.5f);
    set(*plugin, "Mode", 0.0f);
    checkOversizedBlocks(host);

    // 1b. The speed pedal is the Speed knob: MIDI CC 11 at 127 turns it to full, and the knob
    // turned after it is where the pedal is. Measured as how often a tone's level (10 ms windows)
    // swings across its middle as the sweep moves.
    std::printf("The speed pedal:\n");
    {
        const double fs = 48000.0;
        const int block = 256;
        auto swings = [&](juce::AudioPluginInstance& p, float speed, int cc11) {  // speed < 0: as it is
            if (speed >= 0.0f) set(p, "Speed", speed);
            prepare(p, fs, block);
            juce::AudioBuffer<float> buf(2, block);
            std::vector<double> env;
            double acc = 0.0;
            int count = 0;
            for (int pos = 0; pos < (int)(4.0 * fs); pos += block) {
                juce::MidiBuffer midi;
                if (cc11 >= 0) midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, cc11), 0);
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < block; ++k)
                        buf.setSample(c, k, (float)(0.1 * std::sin(2.0 * kPi * 700.0 * (pos + k) / fs)));
                p.processBlock(buf, midi);
                for (int k = 0; k < block; ++k) {
                    acc += (double)buf.getSample(0, k) * buf.getSample(0, k);
                    if (++count == (int)(0.01 * fs)) {
                        env.push_back(std::sqrt(acc / count));
                        acc = 0.0;
                        count = 0;
                    }
                }
            }
            p.releaseResources();
            env.erase(env.begin(), env.begin() + 50);  // the first half second: the knobs settle
            const auto [lo, hi] = std::minmax_element(env.begin(), env.end());
            const double mid = 0.5 * (*lo + *hi), band = 0.2 * (*hi - *lo);
            int n = 0, side = 0;
            for (const double v : env) {
                const int now = v > mid + band ? 1 : v < mid - band ? -1 : side;
                if (now != side && side != 0) ++n;
                side = now;
            }
            return n;
        };
        const int slow = swings(*plugin, 0.0f, -1);
        const int full = swings(*plugin, 1.0f, -1);
        auto fresh = host.create(fs, block);
        const int midi = swings(*fresh, 0.0f, 127);
        const float turned = param(*fresh, "Speed")->getValue();
        const int back = swings(*fresh, 0.0f, -1);
        const auto near = [](int a, int b) { return std::abs(a - b) <= std::max(2, b / 5); };
        check(full > 4 * slow + 4 && near(midi, full) && turned > 0.999f && near(back, slow),
              juce::String::formatted("swings in 3.5 s: Speed 0 %d, full %d; CC 11 at 127 %d, Speed turned to "
                                      "%.2f; Speed back to 0 %d",
                                      slow, full, midi, 10.0f * turned, back));
    }

    // 2. Every model, chosen through the saved state, plays its engine: a quiet tone through
    // the sweep, at the same level as the engine at the circuit's rate (the LFO starts with
    // the circuit, so both sweep alike). An unknown id falls back to the first model.
    std::printf("Every model through the plugin (state restore; single coil):\n");
    {
        const std::array<double, phase::kMaxKnobs> rot{0.5, 1.0};
        const std::array<const char*, phase::kMaxKnobs> names{"Speed", "Depth"};
        const double amp = 0.01, f = 440.0, fs = 48000.0, seconds = 2.0;
        auto pluginTone = [&](int mode) {
            for (size_t i = 0; i < rot.size(); ++i) set(*plugin, names[i], (float)rot[i]);
            set(*plugin, "Mode", (float)mode);
            prepare(*plugin, fs, 256);
            render(*plugin, fs, 256, f, amp, 0.01);  // an LV2 host passes the settings on with the audio;
            plugin->releaseResources();              // then the circuit starts over with them, as the engine does
            prepare(*plugin, fs, 256);
            const auto out = render(*plugin, fs, 256, f, amp, seconds);
            plugin->releaseResources();
            return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - plugin->getLatencySamples(), f, fs);
        };
        auto engineTone = [&](const phase::PhaseModel& m, int mode,
                              std::optional<phase::PartValues> parts = std::nullopt) {
            const double rate = 2.0 * fs;  // the plugin's at quality normal
            phase::Phaser e;
            e.setPositions(phase::positionsFor(m, rot));
            e.setMode(mode);
            e.prepare(m, rate, {.source = pedal::Source::SingleCoil, .parts = parts});
            const int n = (int)(seconds * rate);
            std::vector<float> y((size_t)n);
            for (int k = 0; k < n; ++k) y[(size_t)k] = (float)e.process(amp * std::sin(2.0 * kPi * f * k / rate));
            return toneLevelDb(y.data(), n, f, rate) + m.levelTrimDb;
        };
        for (const phase::PhaseModel* m : phase::models::all()) {
            const juce::String saved = withModel(*plugin, m->id);
            for (int mode = 0; mode < (m->hasModes() ? 2 : 1); ++mode) {
                const double got = pluginTone(mode), want = engineTone(*m, mode);
                check(saved == m->id && std::abs(got - want) < 0.5,
                      juce::String(m->id).paddedRight(' ', 10) + juce::String(m->hasModes() ? m->modes[mode] : "") +
                          juce::String::formatted("  %.2f dB, engine %.2f dB", got, want));
            }
        }
        withModel(*plugin, "no-such-model");
        const double got = pluginTone(0), want = engineTone(*phase::models::all()[0], 0);
        check(std::abs(got - want) < 0.5,
              juce::String::formatted("unknown model id falls back to the first model (%.2f dB)", got));

        // The Guts panel's part values, restored with the project: the plugin plays the engine
        // built with them, and they move the sound.
        auto devCheck = [&](const phase::PhaseModel& m, const std::vector<std::pair<int, double>>& changes,
                            const char* what) {
            withModel(*plugin, m.id);
            auto xml = pluginStateXml(*plugin);
            if (xml == nullptr) return check(false, juce::String("Guts values: ") + what + " (no state)");
            xml->deleteAllChildElementsWithTagName("dev");
            auto* node = xml->createNewChildElement("dev")->createNewChildElement(m.id);
            phase::PartValues parts = m.defaultParts();
            for (const auto& [i, v] : changes) {
                node->setAttribute(m.parts[(size_t)i].key, v);
                parts[(size_t)i] = v;
            }
            setPluginStateXml(*plugin, *xml);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            xml = pluginStateXml(*plugin);
            const auto* back = xml ? xml->getChildByName("dev") : nullptr;
            const bool kept = back != nullptr && back->getChildByName(m.id) != nullptr;
            const double tuned = pluginTone(0), want = engineTone(m, 0, parts), stock = engineTone(m, 0);
            check(kept && std::abs(tuned - want) < 0.5 && std::abs(tuned - stock) > 1.0,
                  juce::String::formatted("Guts values: %s  %.2f dB (engine %.2f, stock %.2f)", what, tuned, want, stock));
            xml->deleteAllChildElementsWithTagName("dev");
            setPluginStateXml(*plugin, *xml);
        };
        devCheck(phase::models::phase90, {{0, 160e3}}, "phase90 trim 160k");
        devCheck(phase::models::phase45, {{0, 120e3}, {4, 4.4}}, "phase45 trim 120k, bias line 4.4 V");
        devCheck(phase::models::univibe, {{4, 20e3}}, "univibe LDR1 20k in full light");
        devCheck(phase::models::smallstone, {{1, 470.0}}, "smallstone R18 470, the sweep higher");
        devCheck(phase::models::tremulator, {{0, 50.0}}, "tremulator trimmer at its stop, the LED brighter");
        withModel(*plugin, phase::models::all()[0]->id);
    }

    // 3. Phase off: the dry signal, delayed by the oversampling's latency.
    {
        set(*plugin, "Phase on", 0.0f);
        prepare(*plugin, 48000.0, 256);
        const auto out = render(*plugin, 48000.0, 256, 440.0, 0.25, 0.5);
        const int lat = plugin->getLatencySamples();
        double maxErr = 0.0;
        for (int k = out.getNumSamples() / 2; k < out.getNumSamples(); ++k)  // the second half
            maxErr = std::max(maxErr, std::abs(out.getSample(0, k) - 0.25 * std::sin(2.0 * kPi * 440.0 * (k - lat) / 48000.0)));
        check(maxErr < 1e-4, juce::String::formatted("phase off passes the dry signal (max error %.1e)", maxErr));
        set(*plugin, "Phase on", 1.0f);
        plugin->releaseResources();
    }

    // 4. Editor opens.
    checkPartKeys(phase::models::all());
    checkEditor(*plugin);
    plugin.reset();
    return finish();
}
