#include "Parameters.h"

namespace params {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(knobParameter(id::volume, "Volume", 0.5f));
    layout.add(knobParameter(id::sustain, "Sustain", 0.6f));
    layout.add(knobParameter(id::eq, "EQ", 0.5f));
    layout.add(sourceParameter());
    layout.add(driveParameter(-12.0f, 24.0f));
    layout.add(outputParameter(-36.0f, 24.0f));
    layout.add(qualityParameter(false));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::compOn, 1}, "Comp on", true));
    return layout;
}

}  // namespace params
