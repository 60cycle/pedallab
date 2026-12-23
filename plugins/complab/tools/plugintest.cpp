// Loads the built VST3 the way a host does and checks it end to end.
//
//   compplugintest "<path>/CompLab.vst3"
//
// Exit code 0 when every check passes.
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "Comp.h"
#include "PluginTest.h"
#include "models/Models.h"

using namespace plugintest;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: compplugintest <plugin.vst3>\n");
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
    for (auto name : {"Volume", "Sustain", "EQ", "Source", "Drive", "Output", "Quality", "Comp on"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);

    // 1. Robustness and CPU across rates and block sizes, the knobs automated every block.
    std::printf("Rendering with the knobs moving (single coil, quality normal):\n");
    checkRendering(*plugin, 3.0, [&](int pos, double fs) {
        set(*plugin, "Sustain", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.7 * pos / fs)));
        set(*plugin, "Volume", (float)(0.7 + 0.3 * std::sin(2.0 * kPi * 1.1 * pos / fs)));
    });
    checkOversizedBlocks(host);
    checkDriveMatch(host);

    // 2. Every model, chosen through the saved state, plays its engine: a tone at the same level as
    // the engine at the circuit's rate, one it leaves alone and one it holds down. An unknown id
    // falls back to the first model.
    std::printf("Every model through the plugin (state restore; single coil):\n");
    {
        const std::array<double, comp::kMaxKnobs> rot{0.7, 0.9, 0.3};
        const std::array<const char*, comp::kMaxKnobs> names{"Volume", "Sustain", "EQ"};
        const double f = 440.0, quiet = 0.002, loud = 0.2, seconds = 1.0;
        auto pluginTone = [&](double amp) {
            for (size_t i = 0; i < rot.size(); ++i) set(*plugin, names[i], (float)rot[i]);
            prepare(*plugin, 48000.0, 256);
            const auto out = render(*plugin, 48000.0, 256, f, amp, seconds);
            plugin->releaseResources();
            return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - plugin->getLatencySamples(), f, 48000.0);
        };
        auto engineTone = [&](const comp::CompModel& m, double amp,
                              std::optional<comp::PartValues> parts = std::nullopt) {
            comp::Comp e;
            e.setPositions(comp::positionsFor(m, rot));
            e.prepare(m, 96000.0, {.source = pedal::Source::SingleCoil, .parts = parts});
            const int n = (int)(seconds * 96000.0);
            std::vector<float> y((size_t)n);
            for (int k = 0; k < n; ++k) y[(size_t)k] = (float)e.process(amp * std::sin(2.0 * kPi * f * k / 96000.0));
            return toneLevelDb(y.data(), n, f, 96000.0) + m.levelTrimDb;
        };
        for (const comp::CompModel* m : comp::models::all()) {
            const juce::String saved = withModel(*plugin, m->id);
            const double gotQuiet = pluginTone(quiet), wantQuiet = engineTone(*m, quiet);
            const double gotLoud = pluginTone(loud), wantLoud = engineTone(*m, loud);
            check(saved == m->id && std::abs(gotQuiet - wantQuiet) < 0.5 && std::abs(gotLoud - wantLoud) < 0.5,
                  juce::String(m->id).paddedRight(' ', 10) +
                      juce::String::formatted("quiet %.2f dB, engine %.2f dB; loud %.2f dB, engine %.2f dB", gotQuiet,
                                              wantQuiet, gotLoud, wantLoud));
            const double held = 20.0 * std::log10(loud / quiet) - (gotLoud - gotQuiet);
            check(held > 10.0, juce::String(m->id).paddedRight(' ', 10) +
                                   juce::String::formatted("compresses: 40 dB more in, %.1f dB more out", 40.0 - held));
        }
        withModel(*plugin, "no-such-model");
        const double got = pluginTone(quiet), want = engineTone(*comp::models::all()[0], quiet);
        check(std::abs(got - want) < 0.5,
              juce::String::formatted("unknown model id falls back to the first model (%.2f dB)", got));

        // The Guts panel's part values, restored with the project.
        auto gutsCheck = [&](const comp::CompModel& m, const std::vector<std::pair<int, double>>& changes,
                             const char* what) {
            checkGutsTone(*plugin, m, changes, what, [&] { return pluginTone(loud); },
                          [&](std::optional<comp::PartValues> parts) { return engineTone(m, loud, parts); });
        };
        gutsCheck(comp::models::squeezer, {{0, 8e3}}, "squeezer bias trimmer 8k");
        gutsCheck(comp::models::diamond, {{0, 150e3}}, "diamond vactrol 150k at 1 mA");
        withModel(*plugin, comp::models::all()[0]->id);
    }

    // 3. Compressor off: the dry signal, delayed by the oversampling's latency. The Output knob, and
    // the state a host saves.
    std::printf("Footswitch, level and state:\n");
    checkDry(*plugin, "Comp on", "comp off");
    checkOutputLevel(*plugin);
    checkStateRoundTrip(*plugin, {{"Sustain", 0.3f}, {"Volume", 0.8f}, {"EQ", 0.2f}, {"Source", 1.0f}},
                        {{"Sustain", 1.0f}, {"Volume", 0.5f}, {"EQ", 0.5f}, {"Source", 0.0f}});
    plugin->releaseResources();

    // 4. Every part's key, and the editor.
    checkPartKeys(comp::models::all());
    checkEditor(*plugin);
    plugin.reset();
    return finish();
}
