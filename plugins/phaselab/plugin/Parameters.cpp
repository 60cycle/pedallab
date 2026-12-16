#include "Parameters.h"

namespace params {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(knobParameter(id::speed, "Speed", 0.4f));
    layout.add(knobParameter(id::depth, "Depth", 1.0f));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::mode, 1}, "Mode", StringArray{"Up", "Down"}, 0));
    layout.add(sourceParameter());
    layout.add(driveParameter(-12.0f, 24.0f));
    layout.add(outputParameter(-36.0f, 24.0f));
    // Normal by default: a phaser is nearly linear, and its circuit is the labs' biggest.
    layout.add(qualityParameter(false));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::phaseOn, 1}, "Phase on", true));
    // The speed pedal: at the heel Speed is the knob's, at the toe full.
    layout.add(pedalParameter(0.0f));
    layout.add(expressionParameter());
    addPedalSetup(layout);
    return layout;
}

}  // namespace params
