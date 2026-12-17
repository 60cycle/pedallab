#include "Parameters.h"

namespace params {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(knobParameter(id::volume, "Volume", 0.7f));
    layout.add(knobParameter(id::fuzz, "Fuzz", 1.0f));
    layout.add(knobParameter(id::tone, "Tone", 0.5f));
    // The guitar's own volume knob, in front of the pedal (passive guitar sources only).
    layout.add(knobParameter(id::guitarVolume, "Guitar volume", 1.0f));
    layout.add(sourceParameter());
    layout.add(driveParameter(-12.0f, 24.0f));
    layout.add(outputParameter(-36.0f, 24.0f));
    layout.add(qualityParameter(true));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::fuzzOn, 1}, "Fuzz on", true));
    // The volume pedal is the guitar's volume knob, heel 0 to toe full: no position of its own.
    layout.add(expressionParameter());
    addPedalSetup(layout);
    return layout;
}

}  // namespace params
