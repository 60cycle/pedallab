// Renders the plugin editor to PNG files, one per wah model, the Guts panel for the models with
// part values (dev-<id>.png) and the gear's settings (settings.png), for checking the layout
// without a host:
//
//   editorshot <out-dir> [--native]
//
// Builds the processor and editor directly (not through VST3), offscreen.
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

#include "../plugin/DevPanel.h"
#include "../plugin/PluginEditor.h"
#include "../plugin/PluginProcessor.h"
#include "../plugin/SettingsPanel.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: editorshot <out-dir> [--native]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    dir.createDirectory();

    WahLabProcessor processor;
    processor.setPlayConfigDetails(2, 2, 48000.0, 512);
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (argc > 2 && juce::String(argv[2]) == "--native") {
        const auto* limits = editor->getConstrainer();
        editor->setSize(limits->getMaximumWidth(), limits->getMaximumHeight());
    }
    for (const wah::WahModel* m : wah::models::all()) {
        processor.setModel(*m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(150);  // editor timers
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile(juce::String(m->id) + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(image, out);
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
    }
    for (const wah::WahModel* m : wah::models::all()) {
        if (m->numParts() == 0) continue;
        processor.setModel(*m);
        ui::DevPanel panel(processor);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(1500);  // the background readout
        const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile("dev-" + juce::String(m->id) + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(image, out);
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
    }
    {
        ui::SettingsPanel panel(processor);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
        const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile("settings.png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(image, out);
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
    }
    editor.reset();
    return 0;
}
