// Renders the plugin editor to PNG files, one per wah model (AUTO off, so its knobs are taped),
// AUTO's ENV and LFO (auto-env.png, auto-lfo.png: the knobs each leaves idle taped), the Guts panel
// for the models with part values (guts-<id>.png), the gear's settings and About (shootSettings),
// matching DRIVE (shootDriveMatch), the first-open pedal question (shootPedalQuestion), the support
// card (shootSupport), the notices without the art (shootArtNotice), the model menu
// (model-menu.png), the top bar's presets, A/B and blind mode (shootPresets) and the tooltips
// (tip-<n>.png), for checking the layout without a host (EditorShot.h):
//
//   editorshot <out-dir> [--native]
#include <cstdio>

#include "../plugin/PluginProcessor.h"
#include "EditorShot.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: editorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    WahLabProcessor processor;
    auto editor = editorshot::openEditor(processor, argc > 2 && juce::String(argv[2]) == "--native");
    for (const wah::WahModel* m : wah::models::all()) {
        processor.setModel(*m);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + ".png"));
    }
    auto* autoMode = processor.apvts.getParameter(params::id::autoMode);
    autoMode->setValueNotifyingHost(autoMode->convertTo0to1(1.0f));
    editorshot::shoot(*editor, dir.getChildFile("auto-env.png"));
    autoMode->setValueNotifyingHost(autoMode->convertTo0to1(2.0f));
    editorshot::shoot(*editor, dir.getChildFile("auto-lfo.png"));
    autoMode->setValueNotifyingHost(autoMode->getDefaultValue());
    for (const wah::WahModel* m : wah::models::all()) {
        if (m->numParts() == 0) continue;
        processor.setModel(*m);
        // the background readout takes a moment
        editorshot::shootGuts(*editor, dir.getChildFile("guts-" + juce::String(m->id) + ".png"), 1500);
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
