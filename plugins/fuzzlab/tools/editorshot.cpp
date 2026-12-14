// Renders the plugin editor to PNG files, one per fuzz model, the same with the fuzz off
// (<id>-off.png), the Guts panel per model (dev-<id>.png) and the gear's settings (settings.png),
// for checking the layout without a host:
//
//   fuzzeditorshot <out-dir> [--native]
//
// Builds the processor and editor directly (not through VST3), offscreen.
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

#include "../plugin/DevPanel.h"
#include "../plugin/PluginEditor.h"
#include "../plugin/PluginProcessor.h"
#include "../plugin/SettingsPanel.h"

namespace {
void shoot(juce::Component& editor, const juce::File& file) {
    juce::MessageManager::getInstance()->runDispatchLoopUntil(150);  // editor timers
    const auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::printf("%s\n", file.getFullPathName().toRawUTF8());
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: fuzzeditorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    FuzzLabProcessor processor;
    processor.setPlayConfigDetails(2, 2, 48000.0, 512);
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (argc > 2 && juce::String(argv[2]) == "--native") {
        const auto* limits = editor->getConstrainer();
        editor->setSize(limits->getMaximumWidth(), limits->getMaximumHeight());
    }
    auto* on = processor.apvts.getParameter(params::id::fuzzOn);
    for (const fuzz::FuzzModel* m : fuzz::models::all()) {
        processor.setModel(*m);
        on->setValueNotifyingHost(1.0f);
        shoot(*editor, dir.getChildFile(juce::String(m->id) + ".png"));
        on->setValueNotifyingHost(0.0f);
        shoot(*editor, dir.getChildFile(juce::String(m->id) + "-off.png"));
    }
    on->setValueNotifyingHost(1.0f);
    for (const fuzz::FuzzModel* m : fuzz::models::all()) {
        processor.setModel(*m);
        ui::DevPanel panel(processor);
        shoot(panel, dir.getChildFile("dev-" + juce::String(m->id) + ".png"));
    }
    {
        ui::SettingsPanel panel(processor);
        shoot(panel, dir.getChildFile("settings.png"));
    }
    editor.reset();
    return 0;
}
