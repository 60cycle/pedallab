// Renders the plugin editor to PNG files, one per fuzz model, the same with the fuzz off
// (<id>-off.png), the Guts panel per model (guts-<id>.png) and with a value changed
// (guts-edited.png), the gear's settings and About (shootSettings), the support card (shootSupport),
// the model menu (model-menu.png), the top bar's presets, A/B and blind mode (shootPresets) and the
// tooltips (tip-<n>.png). The buffered source (buffered.png) shows the taped guitar knob. Check the
// layout without a host (EditorShot.h) with
//
//   fuzzeditorshot <out-dir> [--native]
#include <cstdio>

#include "../plugin/PluginEditor.h"
#include "../plugin/PluginProcessor.h"
#include "EditorShot.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: fuzzeditorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    FuzzLabProcessor processor;
    auto editor = editorshot::openEditor(processor, argc > 2 && juce::String(argv[2]) == "--native");
    // Check the taped guitar knob and its return when a passive source is selected.
    auto* source = processor.apvts.getParameter(params::id::source);
    source->setValueNotifyingHost(0.0f);
    editorshot::shoot(*editor, dir.getChildFile("buffered.png"));
    source->setValueNotifyingHost(source->getDefaultValue());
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
        auto panel = FuzzLabEditor::createGutsPanel(processor);
        editorshot::shoot(*panel, dir.getChildFile("guts-" + juce::String(m->id) + ".png"));
    }
    {  // a value changed: lit, and EDITED
        processor.tweaks().setValue(0, processor.tweaks().spec(0).value * 1.6);
        auto panel = FuzzLabEditor::createGutsPanel(processor);
        editorshot::shoot(*panel, dir.getChildFile("guts-edited.png"));
        processor.tweaks().resetAll();
    }
    editorshot::shootSettings(*editor, dir);
    editorshot::shootSupport(*editor, dir);
    editorshot::shootModelMenu(*editor, dir);
    editorshot::shootPresets(*editor, processor, dir);
    editorshot::shootTips(*editor, dir);
    editor.reset();
    return 0;
}
