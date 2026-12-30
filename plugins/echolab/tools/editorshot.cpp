// Renders the plugin editor to PNG files, one per echo model as a tone's repeats light the lamps, the
// same with one note on its way along them (<id>-note.png) and with the echo off (<id>-off.png), the
// Guts panel per model (guts-<id>.png), the gear's settings and About (shootSettings), matching
// DRIVE (shootDriveMatch), the support card (shootSupport), the notices without the art
// (shootArtNotice), the model menu (model-menu.png), the top bar's presets, A/B and blind mode
// (shootPresets) and the tooltips (tip-<n>.png). Check the layout without a host (EditorShot.h) with
//
//   echoeditorshot <out-dir> [--native]
#include <cmath>
#include <cstdio>

#include "../plugin/PluginProcessor.h"
#include "EditorShot.h"

namespace {
// Plays `sounding` seconds of a tone, then silence up to `seconds`.
void play(EchoLabProcessor& p, double seconds, double sounding) {
    const int block = 512;
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < (int)(seconds * 48000.0); pos += block) {
        const float level = pos < (int)(sounding * 48000.0) ? 0.25f : 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < block; ++k)
                buf.setSample(c, k, level * (float)std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * (pos + k) / 48000.0));
        p.processBlock(buf, midi);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: echoeditorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    EchoLabProcessor processor;
    auto editor = editorshot::openEditor(processor, argc > 2 && juce::String(argv[2]) == "--native");
    auto* on = processor.apvts.getParameter(params::id::echoOn);
    processor.apvts.getParameter(params::id::repeats)->setValueNotifyingHost(0.65f);
    for (const echo::EchoModel* m : echo::models::all()) {
        const auto shoot = [&](const char* suffix) {
            editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + suffix + ".png"));
        };
        processor.setModel(*m);
        play(processor, 2.5, 2.5);
        shoot("");
        play(processor, 5.0, 0.0);  // the lamps go out
        const double delay = processor.echoes().centreSeconds();
        play(processor, 3.1 * delay, 0.3 * delay);
        shoot("-note");
        on->setValueNotifyingHost(0.0f);
        play(processor, 0.1, 0.1);
        shoot("-off");
        on->setValueNotifyingHost(1.0f);
    }
    for (const echo::EchoModel* m : echo::models::all()) {
        processor.setModel(*m);
        editorshot::shootGuts(*editor, dir.getChildFile("guts-" + juce::String(m->id) + ".png"));
    }
    editorshot::shootSettings(*editor, dir);
    editorshot::shootDriveMatch(*editor, dir);
    editorshot::shootSupport(*editor, dir);
    editorshot::shootArtNotice(*editor, dir);
    editorshot::shootModelMenu(*editor, dir);
    editorshot::shootPresets(*editor, processor, dir);
    editorshot::shootTips(*editor, dir);
    editor.reset();
    return 0;
}
