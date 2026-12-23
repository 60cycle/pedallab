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

std::unique_ptr<AudioParameterFloat> pedalParameter(float rest) {
    return std::make_unique<AudioParameterFloat>(
        ParameterID{id::pedal, 1}, "Pedal", NormalisableRange<float>(0.0f, 1.0f), rest,
        AudioParameterFloatAttributes().withLabel("heel..toe").withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 100.0f)) + " %"; }));
}

std::unique_ptr<AudioParameterFloat> expressionParameter() {
    return std::make_unique<AudioParameterFloat>(
        ParameterID{id::expression, 1}, "Expression", NormalisableRange<float>(0.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel("MIDI learn").withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 127.0f)); }));
}

void addPedalSetup(AudioProcessorValueTreeState::ParameterLayout& layout) {
    auto percent = AudioParameterFloatAttributes().withAutomatable(false).withStringFromValueFunction(
        [](float v, int) { return String(v * 100.0f, 1) + " %"; });
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::rangeLow, 1}, "Pedal range low",
                                                     NormalisableRange<float>(0.0f, 1.0f), 0.0f, percent));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::rangeHigh, 1}, "Pedal range high",
                                                     NormalisableRange<float>(0.0f, 1.0f), 1.0f, percent));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::autoRange, 1}, "Pedal auto range", true,
                                                    AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::invert, 1}, "Pedal invert", false,
                                                    AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterInt>(
        ParameterID{id::midiChannel, 1}, "MIDI channel", 0, 16, 0,
        AudioParameterIntAttributes().withAutomatable(false).withStringFromValueFunction(
            [](int v, int) { return v == 0 ? String("Any") : String(v); })));
    layout.add(std::make_unique<AudioParameterInt>(
        ParameterID{id::midiCc, 1}, "MIDI CC", -1, 127, -1,
        AudioParameterIntAttributes().withAutomatable(false).withStringFromValueFunction(
            [](int v, int) { return v < 0 ? String("Auto") : String(v); })));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::pedalConnected, 1}, "Pedal connected", true,
                                                    AudioParameterBoolAttributes().withAutomatable(false)));
}

StringArray pedalSetupIds() {
    return {id::expression, id::rangeLow, id::rangeHigh, id::autoRange,
            id::invert, id::midiChannel, id::midiCc, id::pedalConnected};
}

void set(AudioProcessorValueTreeState& apvts, const char* paramId, float value) {
    auto* prm = apvts.getParameter(paramId);
    prm->beginChangeGesture();
    prm->setValueNotifyingHost(prm->convertTo0to1(value));
    prm->endChangeGesture();
}

}  // namespace params
