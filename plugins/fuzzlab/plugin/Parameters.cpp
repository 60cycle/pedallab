#include "Parameters.h"

namespace params {

namespace {
const juce::StringArray kSources{"Buffered / line", "Vintage + single coil", "Vintage + humbucker"};
const juce::StringArray kQualities{"Normal (88-96 kHz)", "High (176-192 kHz)"};

juce::String tenths(float v, int) { return juce::String(v * 10.0f, 1); }
}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    // Knob rotations, 0..1 shown as 0..10 like the pedals' own knobs.
    const auto knob = [](const char* paramId, const char* name, float def) {
        return std::make_unique<AudioParameterFloat>(ParameterID{paramId, 1}, name, NormalisableRange<float>(0.0f, 1.0f),
                                                     def, AudioParameterFloatAttributes().withStringFromValueFunction(tenths));
    };
    layout.add(knob(id::volume, "Volume", 0.7f));
    layout.add(knob(id::fuzz, "Fuzz", 1.0f));
    layout.add(knob(id::tone, "Tone", 0.5f));
    // The guitar's own volume knob, in front of the pedal (passive guitar sources only).
    layout.add(knob(id::guitarVolume, "Guitar volume", 1.0f));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{id::source, 1}, "Source", kSources, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterFloat>(
        // Drive: volts at digital full scale, 0 dB = 1 V (a hot single coil).
        ParameterID{id::drive, 1}, "Drive", NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::output, 1}, "Output", NormalisableRange<float>(-36.0f, 24.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{id::quality, 1}, "Quality", kQualities, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::fuzzOn, 1}, "Fuzz on", true));
    return layout;
}

Values::Values(juce::AudioProcessorValueTreeState& apvts)
    : knobs{apvts.getRawParameterValue(id::volume), apvts.getRawParameterValue(id::fuzz),
            apvts.getRawParameterValue(id::tone)},
      guitarVolume(apvts.getRawParameterValue(id::guitarVolume)),
      source(apvts.getRawParameterValue(id::source)),
      drive(apvts.getRawParameterValue(id::drive)),
      output(apvts.getRawParameterValue(id::output)),
      quality(apvts.getRawParameterValue(id::quality)),
      fuzzOn(apvts.getRawParameterValue(id::fuzzOn)) {}

pedal::Source toSource(int choice) {
    switch (choice) {
        case 0: return pedal::Source::Line;
        case 2: return pedal::Source::Humbucker;
        default: return pedal::Source::SingleCoil;
    }
}

}  // namespace params
