// Renders the plugin editor to PNG files, one per fuzz model, the same with the fuzz off
// (<id>-off.png), the Guts panel per model (guts-<id>.png) and with a value changed
// (guts-edited.png), the gear's settings and About (shootSettings), matching DRIVE
// (shootDriveMatch), the first-open pedal question (shootPedalQuestion), the support card
// (shootSupport), the notices without the art (shootArtNotice), the model menu (model-menu.png),
// the top bar's presets, A/B and blind mode (shootPresets) and the tooltips (tip-<n>.png). The
// sources show the guitar knob taped (buffered.png), as a single coil's (single-coil.png) and as a
// humbucker's (humbucker.png); --sources shoots only those, and both knobs at 0
// (single-coil-min.png, humbucker-min.png). Check the layout without a host (EditorShot.h) with
//
//   fuzzeditorshot <out-dir> [--native] [--sources]
#include <cstdio>

#include "../plugin/PluginProcessor.h"
#include "EditorShot.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: fuzzeditorshot <out-dir> [--native] [--sources]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    FuzzLabProcessor processor;
    const juce::StringArray args(argv, argc);
    auto editor = editorshot::openEditor(processor, args.contains("--native"));
    // The guitar knob: taped (BUF), and each pickup's own knob (HB, then SC, the default).
    auto* source = processor.apvts.getParameter(params::id::source);
    source->setValueNotifyingHost(0.0f);
    editorshot::shoot(*editor, dir.getChildFile("buffered.png"));
    source->setValueNotifyingHost(1.0f);
    editorshot::shoot(*editor, dir.getChildFile("humbucker.png"));
    source->setValueNotifyingHost(source->getDefaultValue());
    editorshot::shoot(*editor, dir.getChildFile("single-coil.png"));
    if (args.contains("--sources")) {
        auto* volume = processor.apvts.getParameter(params::id::guitarVolume);
        volume->setValueNotifyingHost(0.0f);
        editorshot::shoot(*editor, dir.getChildFile("single-coil-min.png"));
        source->setValueNotifyingHost(1.0f);
        editorshot::shoot(*editor, dir.getChildFile("humbucker-min.png"));
        return 0;
    }
    auto* on = processor.apvts.getParameter(params::id::fuzzOn);
    for (const fuzz::FuzzModel* m : fuzz::models::all()) {
        processor.setModel(*m);
        on->setValueNotifyingHost(1.0f);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + ".png"));
        on->setValueNotifyingHost(0.0f);
        editorshot::shoot(*editor, dir.getChildFile(juce::String(m->id) + "-off.png"));
    }
    on->setValueNotifyingHost(1.0f);
    for (const fuzz::FuzzModel* m : fuzz::models::all()) {
        processor.setModel(*m);
        editorshot::shootGuts(*editor, dir.getChildFile("guts-" + juce::String(m->id) + ".png"));
    }
    {  // a value changed: lit, and EDITED
        processor.tweaks().setValue(0, processor.tweaks().spec(0).value * 1.6);
        editorshot::shootGuts(*editor, dir.getChildFile("guts-edited.png"));
        processor.tweaks().resetAll();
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
