// What every lab's editorshot does: builds the processor and its editor directly (not through
// VST3), offscreen, and renders them and its panels to PNG files for checking the layout without
// a host.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <memory>

namespace editorshot {

// The processor prepared at 48 kHz, and its editor; `native`: at the art's full resolution.
template <typename Processor>
std::unique_ptr<juce::AudioProcessorEditor> openEditor(Processor& processor, bool native) {
    processor.setPlayConfigDetails(2, 2, 48000.0, 512);
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (native) {
        const auto* limits = editor->getConstrainer();
        editor->setSize(limits->getMaximumWidth(), limits->getMaximumHeight());
    }
    return editor;
}

// Renders a component to a PNG once its timers have run for `waitMillis`; prints the path.
inline void shoot(juce::Component& c, const juce::File& file, int waitMillis = 150) {
    juce::MessageManager::getInstance()->runDispatchLoopUntil(waitMillis);
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::printf("%s\n", file.getFullPathName().toRawUTF8());
}

}  // namespace editorshot
