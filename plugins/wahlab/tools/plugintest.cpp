// Loads the built VST3 the way a host does and checks it end to end.
//
//   plugintest "<path>/WahLab.vst3"
//
// Exit code 0 when every check passes.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <chrono>
#include <cmath>
#include <complex>
#include <optional>
#include <cstdio>
#include <cstdlib>
#include <numbers>

#include "Wah.h"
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

// Sets a parameter from text in the plugin's own units ("6", "Envelope", "1" for on).
void setText(juce::AudioPluginInstance& p, const juce::String& name, const juce::String& text) {
    if (auto* prm = param(p, name)) prm->setValueNotifyingHost(prm->getValueForText(text));
}

void setChoice(juce::AudioPluginInstance& p, const juce::String& name, int index, int count) {
    if (auto* prm = param(p, name)) prm->setValueNotifyingHost((float)index / (float)(count - 1));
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

// Level (dB) of a sine at freq in a signal, over whole periods at the end of the buffer.
double toneLevelDb(const float* y, int n, double freq, double fs) {
    const double periods = std::max(1.0, std::floor(0.25 * freq));  // ~0.25 s of whole periods
    const int len = std::min(n, (int)std::lround(periods * fs / freq));
    std::complex<double> acc = 0;
    for (int k = n - len; k < n; ++k) acc += (double)y[k] * std::polar(1.0, -2.0 * kPi * freq * k / fs);
    return 20.0 * std::log10(2.0 * std::abs(acc) / len);
}

// Renders a sine through the plugin and returns the output level at the sine's frequency.
double renderTone(juce::AudioPluginInstance& p, double fs, int block, double freq, double ampDb, double seconds,
                  juce::MidiBuffer* firstBlockMidi = nullptr) {
    const int n = (int)(seconds * fs);
    const int ch = p.getTotalNumOutputChannels();
    juce::AudioBuffer<float> all(ch, n);
    const double amp = juce::Decibels::decibelsToGain(ampDb);
    for (int c = 0; c < ch; ++c)
        for (int k = 0; k < n; ++k) all.setSample(c, k, (float)(amp * std::sin(2.0 * kPi * freq * k / fs)));
    juce::MidiBuffer empty;
    for (int pos = 0; pos < n; pos += block) {
        const int len = std::min(block, n - pos);
        juce::AudioBuffer<float> view(all.getArrayOfWritePointers(), ch, pos, len);
        p.processBlock(view, pos == 0 && firstBlockMidi ? *firstBlockMidi : empty);
    }
    const int latency = p.getLatencySamples();
    return toneLevelDb(all.getReadPointer(0), n - latency, freq, fs);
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
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: plugintest <plugin.vst3>\n");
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
    std::printf("  %s by %s, category %s\n", found[0]->name.toRawUTF8(), found[0]->manufacturerName.toRawUTF8(),
                found[0]->category.toRawUTF8());

    juce::String err;
    auto plugin = formats.createPluginInstance(*found[0], 48000.0, 512, err);
    check(plugin != nullptr, "instantiates" + (err.isEmpty() ? juce::String() : ": " + err));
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
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        for (int block : {37, 512}) {
            plugin->setPlayConfigDetails(2, 2, fs, block);
            plugin->prepareToPlay(fs, block);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
            const int n = (int)(4.0 * fs);
            juce::AudioBuffer<float> buf(2, block);
            juce::MidiBuffer midi;
            double peak = 0.0, cpu = 0.0;
            bool finite = true;
            for (int pos = 0; pos < n; pos += block) {
                param(*plugin, "Pedal")->setValueNotifyingHost((float)(0.5 + 0.5 * std::sin(2.0 * kPi * 1.5 * pos / fs)));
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
                                          plugin->getLatencySamples(), 100.0 * cpu / 4.0));
            plugin->releaseResources();
        }
    }

    // 2. The plugin path (scaling + oversampling) must reproduce the validated engine.
    std::printf("Gain through the plugin vs the engine alone (line source, pedal 50%%, -40 dBFS = 10 mV):\n");
    {
        const double fs = 48000.0;
        setChoice(*plugin, "Source", 0, 3);
        setChoice(*plugin, "Quality", 1, 2);
        param(*plugin, "Pedal")->setValueNotifyingHost(0.5f);
        plugin->setPlayConfigDetails(2, 2, fs, 256);
        plugin->prepareToPlay(fs, 256);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        for (double f : {200.0, 700.0, 1200.0, 3000.0, 8000.0}) {
            const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5);
            const double want = engineTone(*wah::models::all()[0], 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
            check(std::abs(got + 40.0 - want) < 0.25,
                  juce::String::formatted("%5.0f Hz: plugin %+6.2f dB, engine %+6.2f dB", f, got + 40.0, want));
        }

        // 3. MIDI CC 11 rocks the pedal: toe down boosts 2 kHz relative to heel down.
        juce::MidiBuffer heel, toe;
        heel.addEvent(juce::MidiMessage::controllerEvent(1, 11, 0), 0);
        toe.addEvent(juce::MidiMessage::controllerEvent(1, 11, 127), 0);
        const double atHeel = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0, &heel);
        const double atToe = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0, &toe);
        check(atToe - atHeel > 15.0,
              juce::String::formatted("MIDI CC 11: 2 kHz is %.1f dB louder toe down than heel down", atToe - atHeel));

        auto send = [&](juce::AudioPluginInstance& p, int cc, int value, double secs) {
            juce::MidiBuffer mb;
            mb.addEvent(juce::MidiMessage::controllerEvent(1, cc, value), 0);
            return renderTone(p, fs, 256, 2000.0, -40.0, secs, &mb);
        };

        // 3b. Once CC 11 was seen, other controllers (a keyboard's mod wheel) don't take over.
        {
            double lvl = 0.0;
            for (int v : {10, 30, 50, 70, 90, 110}) lvl = send(*plugin, 1, v, 0.1);
            lvl = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0);
            check(std::abs(lvl - atToe) < 0.1,
                  juce::String::formatted("mod wheel (CC 1) ignored after CC 11: %.2f dB change", lvl - atToe));
        }

        // 3c. A cheap pedal on CC 7, channel 1, sending only 0..29 (a real user's pedal):
        //     picked up and calibrated automatically on a fresh instance.
        {
            auto fresh = formats.createPluginInstance(*found[0], fs, 256, err);
            setChoice(*fresh, "Source", 0, 3);
            setChoice(*fresh, "Quality", 1, 2);
            fresh->setPlayConfigDetails(2, 2, fs, 256);
            fresh->prepareToPlay(fs, 256);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            for (int v : {2, 10, 20, 29, 20, 7, 0, 7, 18, 29}) send(*fresh, 7, v, 0.05);
            const double h = send(*fresh, 7, 0, 1.0);
            const double t = send(*fresh, 7, 29, 1.0);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
            const auto ccText = param(*fresh, "MIDI CC")->getCurrentValueAsText();
            const auto chText = param(*fresh, "MIDI channel")->getCurrentValueAsText();
            const auto hiText = param(*fresh, "Pedal range high")->getCurrentValueAsText();
            check(std::abs(h - atHeel) < 0.1 && std::abs(t - atToe) < 0.1 && ccText == "7" && chText == "1",
                  juce::String::formatted("CC 7 pedal (0..29) auto-adopted: heel %+.2f dB (full heel %+.2f), "
                                          "toe %+.2f dB (full toe %+.2f); saved as CC %s, channel %s, range high %s",
                                          h + 40.0, atHeel + 40.0, t + 40.0, atToe + 40.0, ccText.toRawUTF8(),
                                          chText.toRawUTF8(), hiText.toRawUTF8()));
            fresh->releaseResources();
        }

        // 3c'. The same kind of pedal in another mode: CC 0 (bank select) on channel 11,
        //      0..84. Adopted too: a run of changing values is not a bank change.
        {
            auto fresh = formats.createPluginInstance(*found[0], fs, 256, err);
            setChoice(*fresh, "Source", 0, 3);
            setChoice(*fresh, "Quality", 1, 2);
            fresh->setPlayConfigDetails(2, 2, fs, 256);
            fresh->prepareToPlay(fs, 256);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            auto sendOn = [&](int ch, int cc, int value, double secs) {
                juce::MidiBuffer m;
                m.addEvent(juce::MidiMessage::controllerEvent(ch, cc, value), 0);
                return renderTone(*fresh, fs, 256, 2000.0, -40.0, secs, &m);
            };
            for (int v : {20, 41, 59, 74, 84, 60, 22, 0, 41, 77, 84}) sendOn(11, 0, v, 0.05);
            const double h = sendOn(11, 0, 0, 1.0);
            const double t = sendOn(11, 0, 84, 1.0);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
            const auto ccText = param(*fresh, "MIDI CC")->getCurrentValueAsText();
            const auto chText = param(*fresh, "MIDI channel")->getCurrentValueAsText();
            check(std::abs(h - atHeel) < 0.1 && std::abs(t - atToe) < 0.1 && ccText == "0" && chText == "11",
                  juce::String::formatted("CC 0 pedal on channel 11 (0..84) auto-adopted: heel %+.2f dB, toe %+.2f dB; "
                                          "saved as CC %s, channel %s",
                                          h + 40.0, t + 40.0, ccText.toRawUTF8(), chText.toRawUTF8()));
            fresh->releaseResources();
        }

        // 3d. Plectrify-style host MIDI learn: the same pedal arrives as value/127 on the
        //     Expression parameter; auto range makes 0..29 sweep fully.
        {
            auto fresh = formats.createPluginInstance(*found[0], fs, 256, err);
            setChoice(*fresh, "Source", 0, 3);
            setChoice(*fresh, "Quality", 1, 2);
            fresh->setPlayConfigDetails(2, 2, fs, 256);
            fresh->prepareToPlay(fs, 256);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            auto* expr = param(*fresh, "Expression");
            for (int v : {20, 17, 7, 0, 11, 21, 29, 19, 8}) {
                expr->setValueNotifyingHost((float)v / 127.0f);
                renderTone(*fresh, fs, 256, 2000.0, -40.0, 0.05);
            }
            expr->setValueNotifyingHost(0.0f);
            const double h = renderTone(*fresh, fs, 256, 2000.0, -40.0, 1.0);
            expr->setValueNotifyingHost(29.0f / 127.0f);
            const double t = renderTone(*fresh, fs, 256, 2000.0, -40.0, 1.0);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
            const auto hiText = param(*fresh, "Pedal range high")->getCurrentValueAsText();
            check(std::abs(h - atHeel) < 0.1 && std::abs(t - atToe) < 0.1,
                  juce::String::formatted("Expression parameter at 0..29/127 (host MIDI learn): heel %+.2f dB (full %+.2f), "
                                          "toe %+.2f dB (full %+.2f), saved range high %s",
                                          h + 40.0, atHeel + 40.0, t + 40.0, atToe + 40.0, hiText.toRawUTF8()));
            fresh->releaseResources();
        }

        // 4. Learned range and invert apply to the Expression input: with a 20..80 % range,
        //    80 % is full toe; inverted, 20 % is. The Pedal parameter stays unscaled.
        param(*plugin, "Pedal")->setValueNotifyingHost(1.0f);
        const double fullToe = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0);
        param(*plugin, "Pedal auto range")->setValueNotifyingHost(0.0f);
        param(*plugin, "Pedal range low")->setValueNotifyingHost(0.2f);
        param(*plugin, "Pedal range high")->setValueNotifyingHost(0.8f);
        param(*plugin, "Expression")->setValueNotifyingHost(0.8f);
        const double calibrated = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0);
        param(*plugin, "Pedal invert")->setValueNotifyingHost(1.0f);
        param(*plugin, "Expression")->setValueNotifyingHost(0.2f);
        const double inverted = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0);
        param(*plugin, "Pedal")->setValueNotifyingHost(0.999f);
        param(*plugin, "Pedal")->setValueNotifyingHost(1.0f);
        const double rocker = renderTone(*plugin, fs, 256, 2000.0, -40.0, 1.0);
        param(*plugin, "Pedal invert")->setValueNotifyingHost(0.0f);
        param(*plugin, "Pedal auto range")->setValueNotifyingHost(1.0f);
        param(*plugin, "Pedal range low")->setValueNotifyingHost(0.0f);
        param(*plugin, "Pedal range high")->setValueNotifyingHost(1.0f);
        check(std::abs(calibrated - fullToe) < 0.05 && std::abs(inverted - fullToe) < 0.05 &&
                  std::abs(rocker - fullToe) < 0.05,
              juce::String::formatted("range: Expression 80 %% of 20..80 %% %.2f dB, inverted 20 %% %.2f dB, "
                                      "Pedal 100 %% unscaled %.2f dB, full toe %.2f dB",
                                      calibrated + 40.0, inverted + 40.0, rocker + 40.0, fullToe + 40.0));
        plugin->releaseResources();
    }

    // 5. State round trip.
    {
        param(*plugin, "Pedal")->setValueNotifyingHost(0.8f);
        setChoice(*plugin, "Source", 2, 3);
        juce::MemoryBlock state;
        plugin->getStateInformation(state);
        param(*plugin, "Pedal")->setValueNotifyingHost(0.1f);
        setChoice(*plugin, "Source", 0, 3);
        plugin->setStateInformation(state.getData(), (int)state.getSize());
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        check(std::abs(param(*plugin, "Pedal")->getValue() - 0.8f) < 1e-4f &&
                  param(*plugin, "Source")->getCurrentValueAsText() == "Vintage + humbucker",
              "state save and restore");
    }

    // 5b. The newer controls: wah on/off, level and boost, Q, Range and the auto-wah.
    std::printf("Footswitches, voicing and auto-wah (line source, Dunlop GCB-95, pedal 50%%):\n");
    {
        const double fs = 48000.0;
        setChoice(*plugin, "Source", 0, 3);
        param(*plugin, "Pedal")->setValueNotifyingHost(0.5f);
        plugin->setPlayConfigDetails(2, 2, fs, 256);
        plugin->prepareToPlay(fs, 256);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        auto tone = [&](double f, double db = -40.0) { return renderTone(*plugin, fs, 256, f, db, 1.0) - db; };

        setText(*plugin, "Wah on", "0");
        const double dry = tone(1000.0);
        setText(*plugin, "Boost", "6");
        setText(*plugin, "Boost on", "1");
        const double boosted = tone(1000.0);
        setText(*plugin, "Boost on", "0");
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
        setText(*plugin, "Wah on", "1");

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
        param(*plugin, "Pedal")->setValueNotifyingHost(1.0f);
        setText(*plugin, "Auto mode", "Off");
        const double toe = tone(2000.0, -70.0);
        param(*plugin, "Pedal")->setValueNotifyingHost(0.0f);
        const double heel = tone(2000.0, -70.0);
        param(*plugin, "Pedal")->setValueNotifyingHost(0.5f);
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
        plugin->setPlayConfigDetails(2, 2, fs, 256);
        plugin->prepareToPlay(fs, 256);
        auto withModel = [&](const char* id) {
            auto xml = pluginStateXml(*plugin);
            if (xml == nullptr) return juce::String("(no state)");
            xml->setAttribute("model", id);
            setPluginStateXml(*plugin, *xml);
            setChoice(*plugin, "Source", 0, 3);
            setChoice(*plugin, "Quality", 1, 2);
            param(*plugin, "Pedal")->setValueNotifyingHost(0.5f);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            xml = pluginStateXml(*plugin);
            return xml ? xml->getStringAttribute("model") : juce::String("(no state)");
        };
        for (const wah::WahModel* m : wah::models::all()) {
            const juce::String saved = withModel(m->id);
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
        withModel("no-such-model");
        const double got = renderTone(*plugin, fs, 256, 1500.0, -40.0, 1.5) + 40.0;
        const double want =
            engineTone(*wah::models::all()[0], 192000.0, wah::Source::Line, 0.5, 1500.0, 0.01, 1.5) + 40.0;
        check(std::abs(got - want) < 0.25,
              juce::String::formatted("unknown model id falls back to the first model (%+.2f dB)", got));

        // A model's extra knob (CONTOUR on the Bad Horsie 2 Contour) moves its response, and
        // no other model's.
        auto contourSwing = [&](const char* id) {
            withModel(id);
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

        // Dev panel values, restored with a project: the plugin runs the circuit with those part
        // values and that pedal travel (the Bad Horsie's taper follows its LDR range).
        auto withDev = [&](const char* id, std::initializer_list<std::pair<const char*, double>> values) {
            withModel(id);
            auto xml = pluginStateXml(*plugin);
            if (xml == nullptr) return false;
            xml->deleteAllChildElementsWithTagName("dev");  // one model's values at a time
            auto* node = xml->createNewChildElement("dev")->createNewChildElement(id);
            for (const auto& [key, v] : values) node->setAttribute(key, v);
            setPluginStateXml(*plugin, *xml);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            xml = pluginStateXml(*plugin);
            const auto* back = xml ? xml->getChildByName("dev") : nullptr;
            return back != nullptr && back->getChildByName(id) != nullptr;
        };
        {
            const bool saved = withDev("boomerang", {{"part0", 300.0}, {"heel", 0.8}});
            wah::WahModel tuned = wah::models::boomerang;
            tuned.heelRotation = 0.8;
            juce::String detail;
            bool ok = saved;
            double moved = 0.0;
            for (double f : {500.0, 1000.0}) {
                const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5) + 40.0;
                const double want = engineTone(tuned, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5,
                                               wah::PartValues{300.0, 4.7e3, 0.0, 0.0}) + 40.0;
                const double stock = engineTone(wah::models::boomerang, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
                ok &= std::abs(got - want) < 0.25;
                moved = std::max(moved, std::abs(got - stock));
                detail << juce::String::formatted("  %4.0f Hz %+6.2f dB (engine %+6.2f, stock %+6.2f)", f, got, want, stock);
            }
            check(ok && moved > 1.0, "dev values: boomerang L1 loss 300, heel 0.8" + detail);
        }
        {
            const bool saved = withDev("badhorsie2", {{"part1", 500.0}, {"part2", 1e6}});  // LDR 22k at mid travel, stock 32k
            wah::WahModel tuned = wah::models::badhorsie2;
            tuned.taperBase = 1e6 / 500.0;
            juce::String detail;
            bool ok = saved;
            double moved = 0.0;
            for (double f : {500.0, 1500.0}) {
                const double got = renderTone(*plugin, fs, 256, f, -40.0, 1.5) + 40.0;
                const double want = engineTone(tuned, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5,
                                               wah::PartValues{67.0, 500.0, 1e6, 0.0}) + 40.0;
                const double stock = engineTone(wah::models::badhorsie2, 192000.0, wah::Source::Line, 0.5, f, 0.01, 1.5) + 40.0;
                ok &= std::abs(got - want) < 0.25;
                moved = std::max(moved, std::abs(got - stock));
                detail << juce::String::formatted("  %4.0f Hz %+6.2f dB (engine %+6.2f, stock %+6.2f)", f, got, want, stock);
            }
            check(ok && moved > 1.0, "dev values: badhorsie2 LDR 500..1M" + detail);
        }
        if (auto xml = pluginStateXml(*plugin)) {  // back to the models' own values
            xml->deleteAllChildElementsWithTagName("dev");
            setPluginStateXml(*plugin, *xml);
        }
        plugin->releaseResources();
    }

    // 7. Editor opens (needs a display).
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
