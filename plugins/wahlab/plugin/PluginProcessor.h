#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <mutex>

#include "AutoWah.h"
#include "Bypass.h"
#include "DevTuning.h"
#include "LabProcessor.h"
#include "Parameters.h"
#include "PedalSetup.h"
#include "Response.h"
#include "StereoCircuit.h"
#include "Wah.h"
#include "models/Models.h"

class WahLabProcessor : public LabProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater {
public:
    WahLabProcessor();
    ~WahLabProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool acceptsMidi() const override { return true; }  // the expression pedal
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
    const wah::WahModel& model() const { return *activeModel; }
    void setModel(const wah::WahModel& m);
    std::vector<LabModel> labModels() const override;
    void selectModel(const juce::String& id) override;
    juce::NamedValueSet gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const override;
    juce::StringArray setupParameterIds() const override;
    juce::StringArray playingParameterIds() const override;
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp
    // The model as it plays: with the Guts panel's pedal travel (DevTuning::tuned).
    const wah::WahModel& tunedModel() const { return devTuning.tuned(); }

    // The expression pedal's setup (settings panel), and the Guts panel's part values and
    // tuning. Message thread.
    PedalSetup& pedal() { return pedalSetup; }
    PartTweaks& tweaks() { return partTweaks; }
    DevTuning& dev() { return devTuning; }

private:
    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void stateRestored() override;
    void configure();  // rebuilds circuits and oversampling; never on the audio thread while it runs
    void resetSmoothers(double circuitRate, double q, double range, double knob);
    void partsSettled();
    void setActiveModel(const wah::WahModel& m);
    const wah::WahModel& modelFromState() const;
    float outputGain() const;  // level, and the boost footswitch's on top

    // processBlock's steps
    void updateTargets();
    AutoWah::Settings autoSettings() const;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels, double pedalTarget, bool autoOn);

    params::Values values;  // after apvts
    PedalSetup pedalSetup;
    PartTweaks partTweaks;  // its values live in the state
    DevTuning devTuning;    // after partTweaks, which it reads

    const wah::WahModel* activeModel = wah::models::all()[0];  // message thread
    std::atomic<bool> needsConfigure{false};
    wah::PartValues builtParts{};  // what the engines were built with

    // What configure() builds (under configLock) and processBlock runs.
    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    StereoCircuit<wah::Wah> circuit;
    int osFactor = 1;
    double pedalCoeff = 0.0, autoCoeff = 0.0;
    double smoothedPedal = 0.5;
    AutoWah autoWah;
    Bypass bypass;  // the wah on/off footswitch, then level and boost
    juce::SmoothedValue<double> qSmooth, rangeSmooth, knobSmooth;
    juce::SmoothedValue<double> inScale, outScale;
    double modelTrim = 1.0;  // WahModel::levelTrimDb as a gain
    wah::WahModel curveModel = *wah::models::all()[0];  // the pedal curve's model (DevTuning::tuned)
    bool curveStale = true;
    wah::ResponseCurve curve;  // pedal -> pot for the current model and response

    std::atomic<float> effectivePedal{0.5f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabProcessor)
};
