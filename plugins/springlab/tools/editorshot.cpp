// Renders the plugin editor to PNG files, one per reverb model as it plays a tone into the springs,
// the same with the reverb off (<id>-off.png), the Guts panel per model (guts-<id>.png), the gear's
// settings and About (shootSettings), matching DRIVE (shootDriveMatch), the support card
// (shootSupport), the notices without the art (shootArtNotice), the model menu (model-menu.png),
// the top bar's presets, A/B and blind mode (shootPresets) and the tooltips (tip-<n>.png). Check
// the layout without a host (EditorShot.h) with
//
//   springeditorshot <out-dir> [--native]
#include <cmath>
#include <cstdio>

#include "../plugin/PluginProcessor.h"
#include "EditorShot.h"

namespace {
// Plays a tone, so the display has levels and the pan's drive to show.
void play(SpringLabProcessor& p, double seconds) {
    const int block = 512;
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < (int)(seconds * 48000.0); pos += block) {
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < block; ++k)
                buf.setSample(c, k, (float)(0.25 * std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * (pos + k) / 48000.0)));
        p.processBlock(buf, midi);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: springeditorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    SpringLabProcessor processor;
    auto editor = editorshot::openEditor(processor, argc > 2 && juce::String(argv[2]) == "--native");
    auto* on = processor.apvts.getParameter(params::id::reverbOn);
    for (const reverb::ReverbModel* m : reverb::models::all()) {
        processor.setModel(*m);
        on->setValueNotifyingHost(1.0f);
        play(processor, 0.5);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + ".png"));
        on->setValueNotifyingHost(0.0f);
        play(processor, 0.1);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + "-off.png"));
    }
    on->setValueNotifyingHost(1.0f);
    for (const reverb::ReverbModel* m : reverb::models::all()) {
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
