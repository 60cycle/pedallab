// Loads the built VST3 the way a host does and checks it end to end.
//
//   fuzzplugintest "<path>/FuzzLab.vst3"
//
// Exit code 0 when every check passes.
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "Fuzz.h"
#include "PluginTest.h"
#include "models/Models.h"

using namespace plugintest;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: fuzzplugintest <plugin.vst3>\n");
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
    for (auto name : {"Volume", "Fuzz", "Tone", "Guitar volume", "Source", "Drive", "Output", "Quality", "Fuzz on"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);

    // Both guitar knobs read 0..10, and switching the pickup keeps the volume.
    if (auto* guitar = param(*plugin, "Guitar volume")) {
        if (isLv2(*plugin))
            std::printf("  [skip] Guitar volume markings: an LV2 host shows the port's 0..1, not the text\n");
        else
            for (int n = 0; n <= 10; ++n)
                check(guitar->getText(n / 10.0f, 32).getFloatValue() == n, "Guitar volume marking " + juce::String(n));
        set(*plugin, "Guitar volume", 0.4f);
        for (float source : {1.0f, 0.0f, 0.5f}) {
            set(*plugin, "Source", source);
            check(std::abs(guitar->getValue() - 0.4f) < 0.0001f, "Source preserves guitar volume");
        }
        set(*plugin, "Guitar volume", 1.0f);
    }

    // 1. Robustness and CPU across rates and block sizes, the knobs automated every block.
    std::printf("Rendering with the knobs moving (single coil, quality high):\n");
    checkRendering(*plugin, 3.0, [&](int pos, double fs) {
        set(*plugin, "Fuzz", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.7 * pos / fs)));
        set(*plugin, "Guitar volume", (float)(0.6 + 0.4 * std::sin(2.0 * kPi * 1.1 * pos / fs)));
    });
    set(*plugin, "Fuzz", 1.0f);
    set(*plugin, "Guitar volume", 1.0f);
    checkOversizedBlocks(host);
    checkDriveMatch(host);

    // The volume pedal: an expression pedal that is the guitar's volume knob. It turns the knob
    // and so the sound (off at the heel), and it is found, calibrated and set up as every lab's
    // expression pedal is: where it is, by the knob it turns.
    std::printf("Volume pedal (the guitar's volume knob; single coil):\n");
    {
        const double fs = 48000.0, f = 220.0;
        const int block = 256;
        const PedalProbe probe{.pedal = "Guitar volume",
                               .unit = "",
                               .tolerance = 0.01,
                               .setUp = [&](juce::AudioPluginInstance& p) { prepare(p, fs, block); },
                               .play = [&](juce::AudioPluginInstance& p, const juce::MidiBuffer* midi, double seconds) {
                                   render(p, fs, block, f, 0.1, seconds, midi);
                                   return (double)param(p, "Guitar volume")->getValue();
                               }};
        probe.setUp(*plugin);
        juce::MidiBuffer heel, toe;
        heel.addEvent(juce::MidiMessage::controllerEvent(1, 11, 0), 0);
        toe.addEvent(juce::MidiMessage::controllerEvent(1, 11, 127), 0);
        auto levelAfter = [&](const juce::MidiBuffer& midi) {
            probe.play(*plugin, &midi, 0.2);
            const auto out = render(*plugin, fs, block, f, 0.1, 1.0);
            return toneLevelDb(out.getReadPointer(0), out.getNumSamples(), f, fs);
        };
        const double quiet = levelAfter(heel), loud = levelAfter(toe);
        const double atHeel = probe.play(*plugin, &heel, 0.1), atToe = probe.play(*plugin, &toe, 0.1);
        check(atHeel < 0.001 && atToe > 0.999 && loud - quiet > 20.0,
              juce::String::formatted("CC 11 turns the guitar knob: heel %.2f, toe %.2f; %.1f dB at the toe, %.1f dB "
                                      "at the heel",
                                      10.0 * atHeel, 10.0 * atToe, loud, quiet));
        checkExpressionPedal(host, *plugin, probe, atHeel, atToe);
        plugin->releaseResources();
        set(*plugin, "Guitar volume", 1.0f);
    }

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

        // The Guts panel's part values, restored with the project.
        auto gutsCheck = [&](const fuzz::FuzzModel& m, const std::vector<std::pair<int, double>>& changes,
                            const char* what) {
            checkGutsTone(*plugin, m, changes, what, pluginTone,
                          [&](std::optional<fuzz::PartValues> parts) { return engineTone(m, parts); });
        };
        gutsCheck(fuzz::models::fuzzfaceGe, {{0, 150.0}, {3, 5.0}}, "fuzzface_ge Q1 gain 150, Q2 leakage 5 uA");
        gutsCheck(fuzz::models::bigMuff, {{1, 15e3}}, "bigmuff collector loads 15k");
        withModel(*plugin, fuzz::models::all()[0]->id);
        set(*plugin, "Guitar volume", 1.0f);
    }

    // 3. Fuzz off: the dry signal, delayed by the oversampling's latency. The Output knob, and the
    // state a host saves.
    std::printf("Footswitch, level and state:\n");
    checkDry(*plugin, "Fuzz on", "fuzz off");
    checkOutputLevel(*plugin);
    checkStateRoundTrip(*plugin, {{"Fuzz", 0.3f}, {"Tone", 0.8f}, {"Guitar volume", 0.5f}, {"Source", 1.0f}},
                        {{"Fuzz", 1.0f}, {"Tone", 0.5f}, {"Guitar volume", 1.0f}, {"Source", 0.0f}});
    plugin->releaseResources();

    // 4. Every part's key, and the editor.
    checkPartKeys(fuzz::models::all());
    checkEditor(*plugin);
    plugin.reset();
    return finish();
}
