// Loads the built VST3 the way a host does and checks it end to end.
//
//   plugintest "<path>/WahLab.vst3"
//
// Exit code 0 when every check passes.
#include <cmath>
#include <cstdio>
#include <optional>

#include "PluginTest.h"
#include "Wah.h"
#include "models/Models.h"

using namespace plugintest;

namespace {
// Plays a sine at `ampDb` (dBFS) through the plugin; the level it comes out at (dBFS).
double renderTone(juce::AudioPluginInstance& p, double fs, int block, double freq, double ampDb, double seconds,
                  const juce::MidiBuffer* firstBlockMidi = nullptr) {
    const auto out = render(p, fs, block, freq, juce::Decibels::decibelsToGain(ampDb), seconds, firstBlockMidi);
    return toneLevelDb(out.getReadPointer(0), out.getNumSamples() - p.getLatencySamples(), freq, fs);
}

// Same tone straight through the engine at the circuit rate (no oversampling filters), plus the
// model's level trim, which the plugin adds after the circuit.
double engineTone(const wah::WahModel& model, double circuitFs, wah::Source src, double pedal, double freq, double amp,
                  double seconds, std::optional<wah::PartValues> parts = {}) {
    wah::Wah w;
    w.prepare(model, circuitFs, {.source = src, .parts = parts});
    w.setPedal(pedal);
    const int n = (int)(seconds * circuitFs);
    std::vector<float> y((size_t)n);
    for (int k = 0; k < n; ++k) y[(size_t)k] = (float)w.process(amp * std::sin(2.0 * kPi * freq * k / circuitFs));
    return toneLevelDb(y.data(), n, freq, circuitFs) + model.levelTrimDb;
}

// What WahLab saves for a model's Guts values: every part's value, and the pedal travel they give
// (`tuned`, the model with that travel).
GutsValues savedGuts(const wah::WahModel& tuned, const wah::PartValues& parts) {
    GutsValues saved;
    for (int i = 0; i < tuned.numParts(); ++i) saved.emplace_back(tuned.parts[(size_t)i].key, parts[(size_t)i]);
    saved.emplace_back("taper", tuned.taperFor != nullptr ? tuned.taperFor(parts) : tuned.taperBase);
    saved.emplace_back("heel", tuned.heelRotation);
    saved.emplace_back("toe", tuned.toeRotation);
    return saved;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: plugintest <plugin.vst3>\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    Host host(argv[1]);
    auto plugin = host.load();
    if (!plugin) return 1;

    std::printf("Parameters:\n");
    for (auto* prm : plugin->getParameters())
        if (!prm->getName(32).startsWith("MIDI CC"))  // JUCE's hidden VST3 MIDI-CC proxies
            std::printf("    %-12s = %s\n", prm->getName(32).toRawUTF8(), prm->getCurrentValueAsText().toRawUTF8());
    for (auto name : {"Pedal", "Source", "Drive", "Output", "Quality", "Pedal range low", "Pedal range high",
                      "Pedal auto range", "Pedal invert", "MIDI channel", "MIDI CC", "Expression", "Pedal response",
                      "Q", "Range", "Auto mode", "Auto sens", "Auto depth", "Auto attack", "Auto release",
                      "Auto rate", "Wah on", "Boost on", "Boost", "Contour"})
        check(param(*plugin, name) != nullptr, juce::String("has parameter ") + name);

    // 1. Robustness and CPU across rates and block sizes, pedal automated every block.
    std::printf("Rendering with the pedal moving (single coil, quality high):\n");
    checkRendering(*plugin, 4.0, [&](int pos, double fs) {
        set(*plugin, "Pedal", (float)(0.5 + 0.5 * std::sin(2.0 * kPi * 1.5 * pos / fs)));
    });
    checkOversizedBlocks(host);
    checkDriveMatch(host);

    // 2. The plugin path (scaling + oversampling) must reproduce the validated engine.
    std::printf("Gain through the plugin vs the engine alone (line source, pedal 50%%, -40 dBFS = 10 mV):\n");
    {
        const double fs = 48000.0;
        const PedalProbe probe{
            .pedal = "Pedal",
            .unit = " dB",
            .tolerance = 0.1,
            .setUp =
                [&](juce::AudioPluginInstance& p) {
                    set(p, "Source", 0.0f);   // line
                    set(p, "Quality", 1.0f);  // normal
                    prepare(p, fs, 256);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
                },
            .play = [&](juce::AudioPluginInstance& p, const juce::MidiBuffer* midi, double seconds) {
                return renderTone(p, fs, 256, 2000.0, -40.0, seconds, midi) + 40.0;  // the gain at 2 kHz
            }};
        set(*plugin, "Pedal", 0.5f);
        probe.setUp(*plugin);
        for (double f : {200.0, 700.0, 1200.0, 3000.0, 8000.0}) {
            const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5);
            const double want = engineTone(*wah::models::all()[0], 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
            check(std::abs(got + 40.0 - want) < 0.25,
                  juce::String::formatted("%5.0f Hz: plugin %+6.2f dB, engine %+6.2f dB", f, got + 40.0, want));
        }

        // 3. MIDI CC 11 rocks the pedal: toe down boosts 2 kHz relative to heel down. Then the pedal
        //    is found, calibrated and set up as every lab's expression pedal is.
        juce::MidiBuffer heel, toe;
        heel.addEvent(juce::MidiMessage::controllerEvent(1, 11, 0), 0);
        toe.addEvent(juce::MidiMessage::controllerEvent(1, 11, 127), 0);
        const double atHeel = probe.play(*plugin, &heel, 1.0);
        const double atToe = probe.play(*plugin, &toe, 1.0);
        check(atToe - atHeel > 15.0,
              juce::String::formatted("MIDI CC 11: 2 kHz is %.1f dB louder toe down than heel down", atToe - atHeel));
        checkExpressionPedal(host, *plugin, probe, atHeel, atToe);
        plugin->releaseResources();
    }

    // 4. State round trip, with audio running between the steps as in a host: the Expression saved
    //    away from its default first, then the Pedal and the source (humbucker).
    {
        const auto state = checkStateRoundTrip(*plugin, {{"Expression", 0.2f}, {"Pedal", 0.8f}, {"Source", 1.0f}},
                                               {{"Pedal", 0.1f}, {"Source", 0.0f}});

        // A new instance given the state (a project loading, or an LV2 host preparing it) plays
        // the saved Pedal: the saved Expression is not a pedal move.
        auto fresh = host.create(48000.0, 256);
        fresh->setPlayConfigDetails(2, 2, 48000.0, 256);
        fresh->setStateInformation(state.getData(), (int)state.getSize());
        fresh->prepareToPlay(48000.0, 256);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);  // an LV2 instance gets the state after it starts
        const double loaded = renderTone(*fresh, 48000.0, 256, 2000.0, -40.0, 1.0);
        const double saved = renderTone(*plugin, 48000.0, 256, 2000.0, -40.0, 1.0);
        check(std::abs(loaded - saved) < 0.05,
              juce::String::formatted("a loaded state plays its saved Pedal: %+.2f dB, as saved %+.2f dB", loaded + 40.0,
                                      saved + 40.0));
        fresh->releaseResources();
    }

    // 5. The newer controls: wah on/off, level and boost, Q, Range and the auto-wah.
    std::printf("Footswitches, voicing and auto-wah (line source, Dunlop GCB-95, pedal 50%%):\n");
    {
        const double fs = 48000.0;
        set(*plugin, "Source", 0.0f);
        set(*plugin, "Pedal", 0.5f);
        prepare(*plugin, fs, 256);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        auto tone = [&](double f, double db = -40.0) { return renderTone(*plugin, fs, 256, f, db, 1.0) - db; };

        setText(*plugin, "Wah on", "Off");
        const double dry = tone(1000.0);
        setText(*plugin, "Boost", "6");
        setText(*plugin, "Boost on", "On");
        const double boosted = tone(1000.0);
        setText(*plugin, "Boost on", "Off");
        setText(*plugin, "Output", "-6");
        const double quieter = tone(1000.0);
        setText(*plugin, "Output", "0");
        check(std::abs(dry) < 0.05 && std::abs(boosted - 6.0) < 0.05 && std::abs(quieter + 6.0) < 0.05,
              juce::String::formatted("wah off is the dry signal (%+.2f dB); boost 6 dB %+.2f dB; level -6 dB %+.2f dB",
                                      dry, boosted, quieter));
        // bypassed, the output is the input delayed by the reported latency, sample for sample
        {
            tone(1000.0);  // let the level's 20 ms ramp back to 0 dB finish
            const int n = 4096, lat = plugin->getLatencySamples();
            juce::AudioBuffer<float> b(2, n), in(2, n);
            juce::Random rnd(7);
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < n; ++k) in.setSample(c, k, rnd.nextFloat() * 0.2f - 0.1f);
            b.makeCopyOf(in);
            juce::MidiBuffer none;
            for (int pos = 0; pos < n; pos += 256) {
                juce::AudioBuffer<float> view(b.getArrayOfWritePointers(), 2, pos, 256);
                plugin->processBlock(view, none);
            }
            auto errAt = [&](int d) {
                double e = 0.0;
                for (int k = 64; k < n; ++k) e = std::max(e, (double)std::abs(b.getSample(0, k) - in.getSample(0, k - d)));
                return e;
            };
            int best = 0;
            for (int d = 0; d < 32; ++d) if (errAt(d) < errAt(best)) best = d;
            const double err = errAt(lat);
            check(err < 1e-6, juce::String::formatted("wah off: output = input delayed %d samples (max error %.1e; "
                                                      "best match at %d samples)", lat, err, best));
        }
        setText(*plugin, "Wah on", "On");

        // The resonant peak at this pedal position, from the model's SPICE table.
        const double peak = wah::models::gcb95.peakHzAt(wah::models::gcb95.pedalToPot(0.5));
        const double stockPeak = tone(peak);
        setText(*plugin, "Q", "1");
        const double highQ = tone(peak);
        setText(*plugin, "Q", "-1");
        const double lowQ = tone(peak);
        setText(*plugin, "Q", "0");
        check(highQ > stockPeak + 2.0 && lowQ < stockPeak - 4.0,
              juce::String::formatted("Q at the %.0f Hz peak: -1 %+.1f dB, stock %+.1f dB, +1 %+.1f dB", peak, lowQ,
                                      stockPeak, highQ));
        const double before = tone(2.0 * peak);
        setText(*plugin, "Range", "12");
        const double after = tone(2.0 * peak);
        setText(*plugin, "Range", "0");
        check(after > before + 6.0, juce::String::formatted("Range +12: the peak moves to %.0f Hz (%+.1f dB there, was "
                                                            "%+.1f dB)", 2.0 * peak, after, before));

        // envelope: a loud note opens the wah (toe), a quiet one leaves it at the heel
        setText(*plugin, "Auto mode", "Envelope");
        setText(*plugin, "Auto sens", "5");
        setText(*plugin, "Auto depth", "1");
        const double quiet = tone(2000.0, -70.0), loud = tone(2000.0, -20.0);
        set(*plugin, "Pedal", 1.0f);
        setText(*plugin, "Auto mode", "Off");
        const double toe = tone(2000.0, -70.0);
        set(*plugin, "Pedal", 0.0f);
        const double heel = tone(2000.0, -70.0);
        set(*plugin, "Pedal", 0.5f);
        check(std::abs(quiet - heel) < 0.5 && loud - quiet > 12.0,
              juce::String::formatted("auto envelope: 2 kHz gain loud %+.1f dB, quiet %+.1f dB (rocker heel %+.1f, "
                                      "toe %+.1f)", loud, quiet, heel, toe));
        plugin->releaseResources();
    }

    // 6. Every model, chosen through the saved state the way a host restores a project:
    //    the plugin must reproduce that model's engine. An unknown id falls back to the first.
    std::printf("Every model through the plugin (state restore; line source, pedal 50%%, -40 dBFS):\n");
    {
        const double fs = 48000.0;
        prepare(*plugin, fs, 256);
        auto choose = [&](const char* id) {
            const auto saved = withModel(*plugin, id);
            set(*plugin, "Source", 0.0f);   // line
            set(*plugin, "Quality", 1.0f);  // normal
            set(*plugin, "Pedal", 0.5f);
            return saved;
        };
        for (const wah::WahModel* m : wah::models::all()) {
            const juce::String saved = choose(m->id);
            juce::String detail;
            bool ok = saved == m->id;
            for (double f : {500.0, 1500.0}) {
                const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5) + 40.0;
                const double want = engineTone(*m, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
                ok &= std::abs(got - want) < 0.25;
                detail << juce::String::formatted("  %4.0f Hz %+6.2f dB (engine %+6.2f)", f, got, want);
            }
            check(ok, juce::String(m->id).paddedRight(' ', 11) + detail);
        }
        choose("no-such-model");
        const double got = renderTone(*plugin, fs, 256, 1500.0, -40.0, 1.5) + 40.0;
        const double want =
            engineTone(*wah::models::all()[0], 192000.0, wah::Source::Line, 0.5, 1500.0, 0.01, 1.5) + 40.0;
        check(std::abs(got - want) < 0.25,
              juce::String::formatted("unknown model id falls back to the first model (%+.2f dB)", got));

        // A model's extra knob (CONTOUR on the Bad Horsie 2 Contour) moves its response, and
        // no other model's.
        auto contourSwing = [&](const char* id) {
            choose(id);
            double most = 0.0;
            for (double f : {500.0, 1000.0, 2500.0}) {
                setText(*plugin, "Contour", "0");
                const double ccw = renderTone(*plugin, fs, 256, f, -40.0, 1.0);
                setText(*plugin, "Contour", "1");
                const double cw = renderTone(*plugin, fs, 256, f, -40.0, 1.0);
                most = std::max(most, std::abs(cw - ccw));
            }
            setText(*plugin, "Contour", "0.5");
            return most;
        };
        const double contour = contourSwing("badhorsie2contour"), other = contourSwing("gcb95");
        check(contour > 3.0 && other < 0.01,
              juce::String::formatted("Contour knob: badhorsie2contour changes up to %.1f dB, gcb95 %.3f dB",
                                      contour, other));

        // Guts values, restored with a project: the plugin runs the circuit with those part
        // values and that pedal travel (the Bad Horsie's taper follows its LDR range), and the
        // project then saves every value.
        auto withDev = [&](const char* id, const GutsValues& values, const GutsValues& saved) {
            choose(id);
            return restoreGuts(*plugin, id, values, saved);
        };
        {
            wah::WahModel tuned = wah::models::boomerang;
            tuned.heelRotation = 0.8;
            const wah::PartValues parts{300.0, 4.7e3, 0.0, 0.0};
            const bool saved = withDev("boomerang", {{"l1_loss", 300.0}, {"heel", 0.8}}, savedGuts(tuned, parts));
            juce::String detail;
            bool ok = saved;
            double moved = 0.0;
            for (double f : {500.0, 1000.0}) {
                const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5) + 40.0;
                const double want = engineTone(tuned, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5, parts) + 40.0;
                const double stock = engineTone(wah::models::boomerang, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
                ok &= std::abs(got - want) < 0.25;
                moved = std::max(moved, std::abs(got - stock));
                detail << juce::String::formatted("  %4.0f Hz %+6.2f dB (engine %+6.2f, stock %+6.2f)", f, got, want, stock);
            }
            check(ok && moved > 1.0, "Guts values: boomerang L1 loss 300, heel 0.8" + detail);
        }
        {
            wah::WahModel tuned = wah::models::badhorsie2;
            tuned.taperBase = 1e6 / 500.0;
            const wah::PartValues parts{67.0, 500.0, 1e6, 0.0};
            const bool saved = withDev("badhorsie2", {{"ldr_min_toe", 500.0}, {"ldr_max_heel", 1e6}},  // LDR 22k at mid travel, stock 32k
                                       savedGuts(tuned, parts));
            juce::String detail;
            bool ok = saved;
            double moved = 0.0;
            for (double f : {500.0, 1500.0}) {
                const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5) + 40.0;
                const double want = engineTone(tuned, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5, parts) + 40.0;
                const double stock = engineTone(wah::models::badhorsie2, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
                ok &= std::abs(got - want) < 0.25;
                moved = std::max(moved, std::abs(got - stock));
                detail << juce::String::formatted("  %4.0f Hz %+6.2f dB (engine %+6.2f, stock %+6.2f)", f, got, want, stock);
            }
            check(ok && moved > 1.0, "Guts values: badhorsie2 LDR 500..1M" + detail);
        }
        clearGuts(*plugin);
        plugin->releaseResources();
    }

    // 7. Every part's key, and the editor.
    checkPartKeys(wah::models::all());
    checkEditor(*plugin);
    plugin.reset();
    return finish();
}
