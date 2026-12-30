#include "Parameters.h"

namespace params {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(knobParameter(id::time, "Time", 0.5f));
    layout.add(knobParameter(id::repeats, "Repeats", 0.45f));
    layout.add(knobParameter(id::mix, "Mix", 0.5f));
    layout.add(knobParameter(id::gain, "Gain", 0.5f));
    layout.add(knobParameter(id::depth, "Depth", 0.3f));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::mode, 1}, "Mode", StringArray{"Up", "Down"}, 0));
    layout.add(sourceParameter());
    layout.add(driveParameter(-12.0f, 24.0f));
    layout.add(outputParameter(-36.0f, 24.0f));
    layout.add(qualityParameter());
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::echoOn, 1}, "Echo on", true));
    return layout;
}

}  // namespace params
