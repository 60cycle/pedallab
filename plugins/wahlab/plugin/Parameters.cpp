#include "Parameters.h"

#include <cmath>

namespace params {

namespace {
const juce::StringArray kSources{"Buffered / line", "Vintage + single coil", "Vintage + humbucker"};
const juce::StringArray kQualities{"Normal (88-96 kHz)", "High (176-192 kHz)"};
// Order matches wah::Response.
const juce::StringArray kResponses{"Original", "Even sweep", "Linear", "Fast heel", "Fast toe"};
// Order matches AutoWah::Mode.
const juce::StringArray kAutoModes{"Off", "Envelope", "LFO"};

juce::NormalisableRange<float> logRange(float lo, float hi, float centre) {
    juce::NormalisableRange<float> r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}
}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::pedal, 1}, "Pedal", NormalisableRange<float>(0.0f, 1.0f), 0.5f,
        AudioParameterFloatAttributes().withLabel("heel..toe").withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 100.0f)) + " %"; })));
    // For the host's MIDI learn: map an expression pedal here. Auto range and Learn
    // calibrate it, so pedals that only send part of their range still sweep fully.
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::expression, 1}, "Expression", NormalisableRange<float>(0.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel("MIDI learn").withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 127.0f)); })));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{id::source, 1}, "Source", kSources, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterFloat>(
        // Drive: volts at digital full scale, 0 dB = 1 V (a hot single coil).
        ParameterID{id::drive, 1}, "Drive", NormalisableRange<float>(0.0f, 36.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::output, 1}, "Output", NormalisableRange<float>(-36.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{id::quality, 1}, "Quality", kQualities, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::response, 1}, "Pedal response", kResponses, 0,
                                                      AudioParameterChoiceAttributes().withAutomatable(false)));

    // Voicing: Q (the resistor across the tank) and Range (the tank inductor), 0 = stock.
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::q, 1}, "Q", NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return std::abs(v) < 0.005f ? String("stock") : (v > 0 ? "+" : "") + String(roundToInt(v * 100.0f)) + " %";
        })));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::range, 1}, "Range", NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel("st").withStringFromValueFunction([](float v, int) {
            return std::abs(v) < 0.05f ? String("stock") : (v > 0 ? "+" : "") + String(v, 1) + " st";
        })));

    // The extra knob some models have (WahModel::knobName: the Bad Horsie 2 Contour's CONTOUR).
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::contour, 1}, "Contour", NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction(
            [](float v, int) { return String(roundToInt(v * 100.0f)) + " %"; })));

    // Auto-wah: an envelope follower or an LFO moves the pedal.
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::autoMode, 1}, "Auto mode", kAutoModes, 0));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::sens, 1}, "Auto sens",
                                                     NormalisableRange<float>(0.0f, 10.0f, 0.01f), 5.0f,
                                                     AudioParameterFloatAttributes().withStringFromValueFunction(
                                                         [](float v, int) { return String(v, 1); })));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::depth, 1}, "Auto depth", NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return (v < 0 ? "down " : v > 0 ? "up " : "") + String(roundToInt(std::abs(v) * 100.0f)) + " %";
        })));
    auto ms = AudioParameterFloatAttributes().withLabel("ms").withStringFromValueFunction(
        [](float v, int) { return v >= 1000.0f ? String(v / 1000.0f, 2) + " s" : String(roundToInt(v)) + " ms"; });
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::attack, 1}, "Auto attack",
                                                     logRange(1.0f, 200.0f, 15.0f), 10.0f, ms));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::release, 1}, "Auto release",
                                                     logRange(20.0f, 2000.0f, 200.0f), 250.0f, ms));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::rate, 1}, "Auto rate", logRange(0.1f, 10.0f, 1.0f), 1.5f,
        AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction(
            [](float v, int) { return String(v, v < 1.0f ? 2 : 1) + " Hz"; })));

    // Footswitches and the boost after the wah.
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::wahOn, 1}, "Wah on", true));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::boost, 1}, "Boost on", false));
    layout.add(std::make_unique<AudioParameterFloat>(
        ParameterID{id::boostDb, 1}, "Boost", NormalisableRange<float>(0.0f, 12.0f, 0.1f), 6.0f,
        AudioParameterFloatAttributes().withLabel("dB")));

    // Expression pedal setup. Saved with the project; filled in automatically or by Learn.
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
    return layout;
}

Values::Values(juce::AudioProcessorValueTreeState& apvts)
    : pedal(apvts.getRawParameterValue(id::pedal)),
      expression(apvts.getRawParameterValue(id::expression)),
      source(apvts.getRawParameterValue(id::source)),
      drive(apvts.getRawParameterValue(id::drive)),
      output(apvts.getRawParameterValue(id::output)),
      quality(apvts.getRawParameterValue(id::quality)),
      response(apvts.getRawParameterValue(id::response)),
      q(apvts.getRawParameterValue(id::q)),
      range(apvts.getRawParameterValue(id::range)),
      contour(apvts.getRawParameterValue(id::contour)),
      autoMode(apvts.getRawParameterValue(id::autoMode)),
      sens(apvts.getRawParameterValue(id::sens)),
      depth(apvts.getRawParameterValue(id::depth)),
      attack(apvts.getRawParameterValue(id::attack)),
      release(apvts.getRawParameterValue(id::release)),
      rate(apvts.getRawParameterValue(id::rate)),
      wahOn(apvts.getRawParameterValue(id::wahOn)),
      boost(apvts.getRawParameterValue(id::boost)),
      boostDb(apvts.getRawParameterValue(id::boostDb)),
      rangeLow(apvts.getRawParameterValue(id::rangeLow)),
      rangeHigh(apvts.getRawParameterValue(id::rangeHigh)),
      autoRange(apvts.getRawParameterValue(id::autoRange)),
      invert(apvts.getRawParameterValue(id::invert)),
      midiChannel(apvts.getRawParameterValue(id::midiChannel)),
      midiCc(apvts.getRawParameterValue(id::midiCc)) {}

pedal::Source toSource(int choice) {
    switch (choice) {
        case 0: return pedal::Source::Line;
        case 2: return pedal::Source::Humbucker;
        default: return pedal::Source::SingleCoil;
    }
}

void set(juce::AudioProcessorValueTreeState& apvts, const char* paramId, float value) {
    auto* prm = apvts.getParameter(paramId);
    prm->beginChangeGesture();
    prm->setValueNotifyingHost(prm->convertTo0to1(value));
    prm->endChangeGesture();
}

}  // namespace params
