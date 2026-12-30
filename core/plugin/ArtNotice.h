// In the pedal's place when its art can't be shown (ArtFolder.h): what is wrong and how to put it
// right. The sound, the top bar and the settings work as ever; the pedal's controls, which nobody
// could see, are under it.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "ArtFolder.h"

namespace ui {

class ArtNotice : public juce::Component {
public:
    ArtNotice(const juce::String& lab, ArtFolder::State state);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    static constexpr int kWidth = 400, kPad = 20;
    juce::Rectangle<int> card() const;  // centred

    juce::String title;
    juce::TextLayout note, byHand;  // byHand: where a zip's art goes, if it has a place of its own
    int height = 0;
    juce::TextButton get{"Get PedalLab"};
};

}  // namespace ui
