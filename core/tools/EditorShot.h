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

// Writes an image to a PNG file; prints the path.
inline void save(const juce::Image& image, const juce::File& file) {
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::printf("%s\n", file.getFullPathName().toRawUTF8());
}

// Renders a component to a PNG once its timers have run for `waitMillis`; prints the path.
inline void shoot(juce::Component& c, const juce::File& file, int waitMillis = 150) {
    juce::MessageManager::getInstance()->runDispatchLoopUntil(waitMillis);
    save(c.createComponentSnapshot(c.getLocalBounds(), true, 1.0f), file);
}

// Shows each tooltip of the editor's controls as its tooltip window draws it, over the control,
// and renders that part of the editor to tip-<n>.png; prints the paths.
inline void shootTips(juce::Component& editor, const juce::File& dir) {
    juce::TooltipWindow* window = nullptr;
    for (auto* c : editor.getChildren())
        if (auto* w = dynamic_cast<juce::TooltipWindow*>(c)) window = w;
    if (window == nullptr) return;
    int n = 0;
    for (auto* c : editor.getChildren()) {
        auto* client = dynamic_cast<juce::TooltipClient*>(c);
        if (client == nullptr || !c->isVisible() || client->getTooltip().isEmpty()) continue;
        window->displayTip(editor.localPointToGlobal(c->getBounds().getCentre()), client->getTooltip());
        const auto area = window->getBounds().getUnion(c->getBounds()).getIntersection(editor.getLocalBounds());
        save(editor.createComponentSnapshot(area, true, 1.0f), dir.getChildFile("tip-" + juce::String(++n) + ".png"));
        window->hideTip();
    }
}

}  // namespace editorshot
