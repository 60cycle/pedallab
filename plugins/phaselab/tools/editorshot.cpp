// Renders the plugin editor to PNG files, one per phaser model, the same with the switch down
// (<id>-down.png) and with the phase off (<id>-off.png), the speed pedal at the toe (toe.png), the
// Guts panel per model (guts-<id>.png), the gear's settings and About (shootSettings), matching
// DRIVE (shootDriveMatch), the first-open pedal question (shootPedalQuestion), the support card
// (shootSupport), the notices without the art (shootArtNotice), the model menu (model-menu.png),
// the top bar's presets, A/B and blind mode (shootPresets) and the tooltips (tip-<n>.png), for
// checking the layout without a host (EditorShot.h). Before each, a quiet tone plays for a while,
// so the sweep shows its rate.
//
//   phaseeditorshot <out-dir> [--native]
#include <cmath>
#include <cstdio>

#include "../plugin/PluginProcessor.h"
#include "EditorShot.h"

namespace {
// A few seconds of a quiet tone: the sweep's rate measured, the meters showing a level.
void play(PhaseLabProcessor& p, double seconds) {
    const int block = 512;
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < (int)(seconds * 48000.0); pos += block) {
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < block; ++k)
                buf.setSample(c, k, (float)(0.1 * std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * (pos + k) / 48000.0)));
        p.processBlock(buf, midi);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: phaseeditorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    PhaseLabProcessor processor;
    auto editor = editorshot::openEditor(processor, argc > 2 && juce::String(argv[2]) == "--native");
    auto* on = processor.apvts.getParameter(params::id::phaseOn);
    auto* mode = processor.apvts.getParameter(params::id::mode);
    for (const phase::PhaseModel* m : phase::models::all()) {
        processor.setModel(*m);
        play(processor, 2.5);
        on->setValueNotifyingHost(1.0f);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + ".png"));
        mode->setValueNotifyingHost(1.0f);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + "-down.png"));
        mode->setValueNotifyingHost(0.0f);
        on->setValueNotifyingHost(0.0f);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + "-off.png"));
    }
    on->setValueNotifyingHost(1.0f);
    auto* speed = processor.apvts.getParameter(params::id::speed);
    const float speedWas = speed->getValue();
    speed->setValueNotifyingHost(1.0f);
    play(processor, 0.1);
    editorshot::shoot(*editor, dir.getChildFile("toe.png"));
    speed->setValueNotifyingHost(speedWas);
    play(processor, 0.1);
    for (const phase::PhaseModel* m : phase::models::all()) {
        processor.setModel(*m);
        editorshot::shootGuts(*editor, dir.getChildFile("guts-" + juce::String(m->id) + ".png"));
    }
    editorshot::shootSettings(*editor, dir);
    editorshot::shootDriveMatch(*editor, dir);
    editorshot::shootPedalQuestion(*editor, dir);
    editorshot::shootSupport(*editor, dir);
    editorshot::shootArtNotice(*editor, dir);
    editorshot::shootModelMenu(*editor, dir);
    editorshot::shootPresets(*editor, processor, dir);
    editorshot::shootTips(*editor, dir);
    editor.reset();
    return 0;
}
