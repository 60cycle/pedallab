#include "LabParameters.h"

namespace params {

using namespace juce;

std::unique_ptr<AudioParameterChoice> sourceParameter() {
    return std::make_unique<AudioParameterChoice>(
        ParameterID{id::source, 1}, "Source",
        StringArray{"Buffered / line", "Vintage + single coil", "Vintage + humbucker"}, 1,
        AudioParameterChoiceAttributes().withAutomatable(false));
}

pedal::Source toSource(int choice) {
    switch (choice) {
        case 0: return pedal::Source::Line;
        case 2: return pedal::Source::Humbucker;
        default: return pedal::Source::SingleCoil;
    }
}

const char* sourceName(int choice) {
    static const char* const names[] = {"BUFFERED", "SINGLE COIL", "HUMBUCKER"};
    return names[jlimit(0, 2, choice)];
}

std::unique_ptr<AudioParameterFloat> driveParameter(float minDb, float maxDb) {
    return std::make_unique<AudioParameterFloat>(ParameterID{id::drive, 1}, "Drive",
                                                 NormalisableRange<float>(minDb, maxDb, 0.1f), 0.0f,
                                                 AudioParameterFloatAttributes().withLabel("dB"));
}

std::unique_ptr<AudioParameterFloat> outputParameter(float minDb, float maxDb) {
    return std::make_unique<AudioParameterFloat>(ParameterID{id::output, 1}, "Output",
                                                 NormalisableRange<float>(minDb, maxDb, 0.1f), 0.0f,
                                                 AudioParameterFloatAttributes().withLabel("dB"));
}

std::unique_ptr<AudioParameterChoice> qualityParameter(bool highByDefault) {
    return std::make_unique<AudioParameterChoice>(
        ParameterID{id::quality, 1}, "Quality", StringArray{"Normal (88-96 kHz)", "High (176-192 kHz)"},
        highByDefault ? 1 : 0, AudioParameterChoiceAttributes().withAutomatable(false));
}

std::unique_ptr<AudioParameterFloat> knobParameter(const char* paramId, const char* name, float rotation) {
    return std::make_unique<AudioParameterFloat>(
        ParameterID{paramId, 1}, name, NormalisableRange<float>(0.0f, 1.0f), rotation,
        AudioParameterFloatAttributes().withStringFromValueFunction(
            [](float v, int) { return String(v * 10.0f, 1); }));
}

}  // namespace params
