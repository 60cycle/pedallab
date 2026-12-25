// Loads the built VST3 the way a host does and checks it end to end.
//
//   springplugintest "<path>/SpringLab.vst3"
//
// Exit code 0 when every check passes.
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "PluginTest.h"
#include "Reverb.h"
#include "models/Models.h"

using namespace plugintest;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: springplugintest <plugin.vst3>\n");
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
    for (auto name : {"Dwell", "Mix", "Tone", "Tank", "Source", "Drive", "Output", "Quality", "Reverb on", "Crash"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);
    if (isLv2(*plugin))
        std::printf("  [skip] the springs' tail: JUCE's LV2 host reads none from a plugin\n");
    else
        check(plugin->getTailLengthSeconds() >= 3.0, "reports the springs' tail");

    // 1. Robustness and CPU across rates and block sizes, the knobs automated every block.
    std::printf("Rendering with the knobs moving (single coil, quality normal):\n");
    checkRendering(*plugin, 3.0, [&](int pos, double fs) {
        set(*plugin, "Dwell", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.7 * pos / fs)));
        set(*plugin, "Mix", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 1.1 * pos / fs)));
    });
    checkOversizedBlocks(host);
    checkDriveMatch(host);

    // 2. Every model, chosen through the saved state, plays its engine on every pan: a tone at the
    // same level as the engine at the circuit's rate. An unknown id falls back to the first model.
    std::printf("Every model through the plugin (state restore; single coil):\n");
    {
        const std::array<double, reverb::kMaxKnobs> rot{0.6, 0.6, 0.5};
        const std::array<const char*, reverb::kMaxKnobs> names{"Dwell", "Mix", "Tone"};
        const double f = 440.0, amp = 0.1, seconds = 1.0;
        const int pans = (int)reverb::pans().size();
        auto pluginTone = [&](int pan) {
            for (size_t i = 0; i < rot.size(); ++i) set(*plugin, names[i], (float)rot[i]);
            set(*plugin, "Tank", (float)pan / (float)(pans - 1));
            prepare(*plugin, 48000.0, 256);
            const auto out = render(*plugin, 48000.0, 256, f, amp, seconds);
            plugin->releaseResources();
            return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - plugin->getLatencySamples(), f, 48000.0);
        };
        auto engineTone = [&](const reverb::ReverbModel& m, int pan,
                              std::optional<reverb::PartValues> parts = std::nullopt) {
            reverb::Reverb e;
            e.setPositions(reverb::positionsFor(m, rot));
            e.setPan(pan);
            e.prepare(m, 96000.0, {.source = pedal::Source::SingleCoil, .parts = parts});
            const int n = (int)(seconds * 96000.0);
            std::vector<float> y((size_t)n);
            for (int k = 0; k < n; ++k) y[(size_t)k] = (float)e.process(amp * std::sin(2.0 * kPi * f * k / 96000.0));
            return toneLevelDb(y.data(), n, f, 96000.0) + m.levelTrimDb;
        };
        for (const reverb::ReverbModel* m : reverb::models::all()) {
            const juce::String saved = withModel(*plugin, m->id);
            for (int pan = 0; pan < pans; ++pan) {
                const double got = pluginTone(pan), want = engineTone(*m, pan);
                check(saved == m->id && std::abs(got - want) < 0.5,
                      juce::String(m->id).paddedRight(' ', 12) + juce::String(reverb::pans()[(size_t)pan].name).paddedRight(' ', 9) +
                          juce::String::formatted("%.2f dB, engine %.2f dB", got, want));
            }
        }
        withModel(*plugin, "no-such-model");
        const double got = pluginTone(1), want = engineTone(*reverb::models::all()[0], 1);
        check(std::abs(got - want) < 0.5,
              juce::String::formatted("unknown model id falls back to the first model (%.2f dB)", got));

        // The Guts panel's part values, restored with the project.
        auto gutsCheck = [&](const reverb::ReverbModel& m, const std::vector<std::pair<int, double>>& changes,
                             const char* what) {
            checkGutsTone(*plugin, m, changes, what, [&] { return pluginTone(1); },
                          [&](std::optional<reverb::PartValues> parts) { return engineTone(m, 1, parts); });
        };
        gutsCheck(reverb::models::reverb6g15, {{3, 1000.0}}, "6G15 wet coupling cap 1000 pF");
        gutsCheck(reverb::models::princeton, {{2, 10.0}}, "Princeton recovery coupling cap 10 nF");
        withModel(*plugin, reverb::models::all()[0]->id);
    }

    // 3. The kick: silence in, the springs out, once per press.
    std::printf("Crash:\n");
    {
        auto peakOf = [](const juce::AudioBuffer<float>& b) { return b.getMagnitude(0, 0, b.getNumSamples()); };
        set(*plugin, "Crash", 0.0f);
        set(*plugin, "Mix", 1.0f);
        prepare(*plugin, 48000.0, 256);
        const float quiet = peakOf(render(*plugin, 48000.0, 256, 440.0, 0.0, 0.3));
        set(*plugin, "Crash", 1.0f);
        const float kicked = peakOf(render(*plugin, 48000.0, 256, 440.0, 0.0, 0.5));
        set(*plugin, "Crash", 0.0f);
        plugin->releaseResources();
        check(quiet < 1e-4f && kicked > 1e-3f,
              juce::String::formatted("silence stays silent (%.1e), a kick rings (%.1e)", quiet, kicked));
        set(*plugin, "Mix", 0.5f);
    }

    // 4. Reverb off: the dry signal, delayed by the oversampling's latency. The Output knob, and
    // the state a host saves.
    std::printf("Footswitch, level and state:\n");
    checkDry(*plugin, "Reverb on", "reverb off");
    checkOutputLevel(*plugin);
    checkStateRoundTrip(*plugin, {{"Dwell", 0.3f}, {"Mix", 0.8f}, {"Tone", 0.2f}, {"Tank", 1.0f}, {"Source", 1.0f}},
                        {{"Dwell", 1.0f}, {"Mix", 0.5f}, {"Tone", 0.5f}, {"Tank", 0.0f}, {"Source", 0.0f}});
    plugin->releaseResources();

    // 5. Every part's key, and the editor.
    checkPartKeys(reverb::models::all());
    checkEditor(*plugin);
    plugin.reset();
    return finish();
}
