#include "Parameters.h"

namespace params {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(knobParameter(id::dwell, "Dwell", 0.5f));
    layout.add(knobParameter(id::mix, "Mix", 0.5f));
    layout.add(knobParameter(id::tone, "Tone", 0.5f));
    StringArray names;
    for (const reverb::Pan& p : reverb::pans()) names.add(p.name);
    // The pans' order is saved: add new ones at the end. It starts on the 6G15's own, 2 LONG.
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::tank, 1}, "Tank", names, 1));
    layout.add(sourceParameter());
    layout.add(driveParameter(-12.0f, 24.0f));
    layout.add(outputParameter(-36.0f, 24.0f));
    layout.add(qualityParameter());
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::reverbOn, 1}, "Reverb on", true));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::crash, 1}, "Crash", false));
    return layout;
}

}  // namespace params
