// Loads the built VST3 the way a host does and checks it end to end.
//
//   echoplugintest "<path>/EchoLab.vst3"
//
// Exit code 0 when every check passes.
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "Echo.h"
#include "PluginTest.h"
#include "models/Models.h"

using namespace plugintest;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: echoplugintest <plugin.vst3>\n");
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
    for (auto name : {"Time", "Repeats", "Mix", "Gain", "Depth", "Mode", "Source", "Drive", "Output", "Quality", "Echo on"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);
    if (isLv2(*plugin))
        std::printf("  [skip] the repeats' tail: JUCE's LV2 host reads none from a plugin\n");
    else
        check(plugin->getTailLengthSeconds() >= 5.0, "reports the repeats' tail");

    // 1. Robustness and CPU across rates and block sizes, the knobs automated every block and the
    // Mode switch flipped every second, on every model: REPEATS goes up to where they run away.
    for (const echo::EchoModel* m : echo::models::all()) {
        std::printf("Rendering %s with the knobs moving (single coil, quality normal):\n", m->id);
        withModel(*plugin, m->id);
        checkRendering(*plugin, 3.0, [&](int pos, double fs) {
            set(*plugin, "Time", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.7 * pos / fs)));
            set(*plugin, "Repeats", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.4 * pos / fs)));
            set(*plugin, "Mix", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 1.1 * pos / fs)));
            set(*plugin, "Gain", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 0.9 * pos / fs)));
            set(*plugin, "Depth", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 1.3 * pos / fs)));
            set(*plugin, "Mode", (pos / (int)fs) % 2 == 0 ? 0.0f : 1.0f);
        });
    }
    set(*plugin, "Mode", 0.0f);
    withModel(*plugin, echo::models::all()[0]->id);
    checkOversizedBlocks(host);
    checkDriveMatch(host);

    // 2. Every model, chosen through the saved state, plays its engine: a tone at the same level
    // as the engine at the circuit's rate, the LFO still. An unknown id falls back to the first model.
    std::printf("Every model through the plugin (state restore; single coil):\n");
    const std::array<double, echo::kMaxKnobs> rot{0.4, 0.45, 0.7, 0.55, 0.0};
    const std::array<const char*, echo::kMaxKnobs> names{"Time", "Repeats", "Mix", "Gain", "Depth"};
    const auto turnKnobs = [&] {
        for (size_t i = 0; i < rot.size(); ++i) set(*plugin, names[i], (float)rot[i]);
    };
    {
        const double f = 440.0, amp = 0.1, seconds = 2.0;
        auto pluginTone = [&] {
            turnKnobs();
            prepare(*plugin, 48000.0, 256);
            const auto out = render(*plugin, 48000.0, 256, f, amp, seconds);
            plugin->releaseResources();
            return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - plugin->getLatencySamples(), f, 48000.0);
        };
        auto engineTone = [&](const echo::EchoModel& m, std::optional<echo::PartValues> parts = std::nullopt) {
            echo::Echo e;
            e.setPositions(echo::positionsFor(m, rot));
            e.prepare(m, 96000.0, {.source = pedal::Source::SingleCoil, .parts = parts});
            const int n = (int)(seconds * 96000.0);
            std::vector<float> y((size_t)n);
            for (int k = 0; k < n; ++k) y[(size_t)k] = (float)e.process(amp * std::sin(2.0 * kPi * f * k / 96000.0));
            return toneLevelDb(y.data(), n, f, 96000.0) + m.levelTrimDb;
        };
        for (const echo::EchoModel* m : echo::models::all()) {
            const juce::String saved = withModel(*plugin, m->id);
            const double got = pluginTone(), want = engineTone(*m);
            check(saved == m->id && std::abs(got - want) < 0.5,
                  juce::String(m->id).paddedRight(' ', 12) + juce::String::formatted("%.2f dB, engine %.2f dB", got, want));
        }
        withModel(*plugin, "no-such-model");
        const double got = pluginTone(), want = engineTone(*echo::models::all()[0]);
        check(std::abs(got - want) < 0.5,
              juce::String::formatted("unknown model id falls back to the first model (%.2f dB)", got));

        // The Guts panel's part values, restored with the project.
        auto gutsCheck = [&](const echo::EchoModel& m, const std::vector<std::pair<int, double>>& changes,
                             const char* what) {
            checkGutsTone(*plugin, m, changes, what, pluginTone,
                          [&](std::optional<echo::PartValues> parts) { return engineTone(m, parts); });
        };
        gutsCheck(echo::models::dm2, {{1, -4.0}, {2, 700.0}}, "DM-2 chip gain -4 dB, CLOCK trimmer 700k");
        gutsCheck(echo::models::memoryman, {{3, 10.0}, {4, 300.0}}, "Memory Man GAIN 2 at 10k, C43 300 pF");
        gutsCheck(echo::models::echoplex, {{0, -2.5}, {1, 9.0}}, "Echoplex Q5 pinch-off -2.5 V, tape at 9 ips");
    }

    // 3. The echo itself: a short burst comes back once TIME has passed, and again after as long; not
    // at all with MIX on the dry side (the DM-2's ECHO at 0).
    std::printf("The repeats:\n");
    for (const echo::EchoModel* m : echo::models::all()) {
        withModel(*plugin, m->id);
        turnKnobs();
        set(*plugin, "Mix", 1.0f);
        echo::Echo e;
        e.setPositions(echo::positionsFor(*m, rot));
        e.prepare(*m, 96000.0);
        const double fs = 48000.0, delay = e.delaySeconds(), burst = 0.02;
        const auto energyAfter = [&](float mix) {  // over `burst` at 1, 1.5 and 2 delays
            set(*plugin, "Mix", mix);
            prepare(*plugin, fs, 256);
            juce::AudioBuffer<float> b(2, (int)(2.6 * delay * fs));
            b.clear();
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < (int)(burst * fs); ++k)
                    b.setSample(c, k, (float)(0.2 * std::sin(kPi * k / (burst * fs)) * std::sin(2.0 * kPi * 500.0 * k / fs)));
            juce::MidiBuffer midi;
            for (int pos = 0; pos < b.getNumSamples(); pos += 256) {
                juce::AudioBuffer<float> view(b.getArrayOfWritePointers(), 2, pos, std::min(256, b.getNumSamples() - pos));
                plugin->processBlock(view, midi);
            }
            plugin->releaseResources();
            std::array<double, 3> rms{};
            for (size_t w = 0; w < 3; ++w)
                rms[w] = b.getRMSLevel(0, (int)((1.0 + 0.5 * (double)w) * delay * fs) + plugin->getLatencySamples(), (int)(burst * fs));
            return rms;
        };
        const auto wet = energyAfter(1.0f);
        check(wet[0] > 10.0 * wet[1] && wet[2] > 3.0 * wet[1] && wet[2] < wet[0],
              juce::String(m->id).paddedRight(' ', 12) +
                  juce::String::formatted("back after %.0f ms (%.4f), again after %.0f (%.4f), %.5f between", 1e3 * delay,
                                          wet[0], 2e3 * delay, wet[2], wet[1]));
        const auto dry = energyAfter(0.0f);
        check(dry[0] < 0.02 * wet[0], juce::String(m->id).paddedRight(' ', 12) +
                                          juce::String::formatted("no repeats with MIX at 0 (%.5f)", dry[0]));
    }
    withModel(*plugin, echo::models::all()[0]->id);
    turnKnobs();

    // 4. Echo off: the dry signal, delayed by the oversampling's latency. The Output knob, and the
    // state a host saves.
    std::printf("Footswitch, level and state:\n");
    checkDry(*plugin, "Echo on", "echo off");
    checkOutputLevel(*plugin);
    checkStateRoundTrip(*plugin,
                        {{"Time", 0.3f}, {"Repeats", 0.7f}, {"Mix", 0.8f}, {"Gain", 0.2f}, {"Depth", 0.9f}, {"Mode", 1.0f}, {"Source", 1.0f}},
                        {{"Time", 0.6f}, {"Repeats", 0.2f}, {"Mix", 0.5f}, {"Gain", 0.5f}, {"Depth", 0.1f}, {"Mode", 0.0f}, {"Source", 0.0f}});
    plugin->releaseResources();

    // 5. Every part's key, and the editor.
    checkPartKeys(echo::models::all());
    checkEditor(*plugin);
    plugin.reset();
    return finish();
}
