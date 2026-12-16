// WahLab's processor: a wah model (CircuitLab) whose pedal is the wah's own control: the screen,
// automation, an expression pedal or the auto-wah moves it, and the response curve takes it to
// the pot. Q, Range and the model's extra knob (Contour) on top; the boost footswitch after the
// level; and the Guts panel's pedal travel (DevTuning).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "AutoWah.h"
#include "CircuitLab.h"
#include "DevTuning.h"
#include "Parameters.h"
#include "Response.h"
#include "StereoCircuit.h"
#include "Wah.h"
#include "models/Models.h"

class WahLabProcessor : public CircuitLab {
public:
    WahLabProcessor();
    ~WahLabProcessor() override;

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 0.2; }

    // Pedal position the circuit is actually at (after MIDI, range, smoothing and the
    // auto-wah), 0 = heel.
    float getEffectivePedal() const { return effectivePedal.load(std::memory_order_relaxed); }
    // Resonant peak (Hz) the display shows for the current model, response, Range and pedal;
    // 0 if the model has no peak table.
    double displayPeakHz() const;
    double rangeShift() const;  // the factor Range moves the sweep by (within the model's limit)
    // How the pedal travel maps to the pot (the "response" parameter).
    wah::Response response() const {
        return (wah::Response)juce::jlimit(0, wah::kNumResponses - 1, (int)values.response->load());
    }
    bool isWahOn() const { return params::isOn(values.wahOn); }

    // The wah model (saved by id, LabProcessor). Message thread only.
    const wah::WahModel& model() const { return *wah::models::all()[(size_t)modelIndex()]; }
    using CircuitLab::setModel;
    void setModel(const wah::WahModel& m);
    // Its part values and pedal travel (DevTuning::valuesIn).
    juce::NamedValueSet gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const override;
    juce::StringArray playingParameterIds() const override;
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp
    // The model as it plays: with the Guts panel's pedal travel (DevTuning::tuned).
    const wah::WahModel& tunedModel() const { return devTuning.tuned(); }

    // The Guts panel's tuning, beside its part values (tweaks()). Message thread.
    DevTuning& dev() { return devTuning; }

private:
    void gutsChanged() override;
    void buildCircuit(double circuitRate, const std::vector<double>& parts) override;
    void startCircuit(std::unique_ptr<juce::dsp::Oversampling<float>> os, double circuitRate) override;
    void startBlock(double pedalPosition) override;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels) override;
    float outputGain() const override;  // level, and the boost footswitch's on top
    AutoWah::Settings autoSettings() const;

    params::Values values;  // after apvts
    DevTuning devTuning;

    // What buildCircuit builds, and the controls it built them at, until startCircuit.
    std::array<wah::Wah, 2> fresh;
    double builtQ = 0.0, builtRange = 0.0, builtKnob = 0.0;

    // What processBlock runs (startCircuit's, under the lock).
    StereoCircuit<wah::Wah> circuit;
    int osFactor = 1;
    double pedalCoeff = 0.0, autoCoeff = 0.0;
    double pedalTarget = 0.5;  // this block's, from the pedal input
    double smoothedPedal = 0.5;
    AutoWah autoWah;
    juce::SmoothedValue<double> qSmooth, rangeSmooth, knobSmooth, outScale;
    wah::WahModel curveModel = *wah::models::all()[0];  // the pedal curve's model (DevTuning::tuned)
    bool curveStale = true;
    wah::ResponseCurve curve;  // pedal -> pot for the current model and response

    std::atomic<float> effectivePedal{0.5f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabProcessor)
};
