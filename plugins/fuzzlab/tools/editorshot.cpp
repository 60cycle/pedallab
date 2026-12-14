// Renders the plugin editor to PNG files, one per fuzz model, the same with the fuzz off
// (<id>-off.png), the Guts panel per model (dev-<id>.png) and the gear's settings (settings.png),
// for checking the layout without a host (EditorShot.h):
//
//   fuzzeditorshot <out-dir> [--native]
#include <cstdio>

#include "../plugin/DevPanel.h"
#include "../plugin/PluginProcessor.h"
#include "../plugin/SettingsPanel.h"
#include "EditorShot.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: fuzzeditorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    FuzzLabProcessor processor;
    auto editor = editorshot::openEditor(processor, argc > 2 && juce::String(argv[2]) == "--native");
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
        ui::DevPanel panel(processor);
        editorshot::shoot(panel, dir.getChildFile("dev-" + juce::String(m->id) + ".png"));
    }
    {
        ui::SettingsPanel panel(processor);
        editorshot::shoot(panel, dir.getChildFile("settings.png"));
    }
    editor.reset();
    return 0;
}
