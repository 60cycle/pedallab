#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

#include "AutoWah.h"
#include "DevTuning.h"
#include "DryDelay.h"
#include "Parameters.h"
#include "PedalSetup.h"
#include "Response.h"
#include "Wah.h"
#include "models/Models.h"

class WahLabProcessor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater {
public:
    WahLabProcessor();
    ~WahLabProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;

    // Pedal position the circuit is actually at (after MIDI, range, smoothing and the
    // auto-wah), 0 = heel.
    float getEffectivePedal() const { return effectivePedal.load(std::memory_order_relaxed); }
    // Resonant peak (Hz) the display shows for the current model, response, Range and pedal;
    // 0 if the model has no peak table.
    double displayPeakHz() const;
    double rangeShift() const;  // the factor Range moves the sweep by (within the model's limit)
    // Peak levels since the last call (linear, 1 = full scale), for the display's meters.
    float takeInputPeak() { return inPeak.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() { return outPeak.exchange(0.0f, std::memory_order_relaxed); }
    // How the pedal travel maps to the pot (the "response" parameter).
    wah::Response response() const {
        return (wah::Response)juce::jlimit(0, wah::kNumResponses - 1, (int)values.response->load());
    }
    bool isWahOn() const { return params::isOn(values.wahOn); }

    // Wah model. Saved by id in the plugin state (not a parameter: switching rebuilds the
    // circuit, and an id survives models being added or reordered). Message thread only.
    const wah::WahModel& model() const { return *activeModel; }
    void setModel(const wah::WahModel& m);
    // The model as it plays: with the Guts panel's pedal travel (DevTuning::tuned).
    const wah::WahModel& tunedModel() const { return devTuning.tuned(); }

    // The expression pedal's setup (settings panel) and the Guts panel's tuning. Message thread.
    PedalSetup& pedal() { return pedalSetup; }
    DevTuning& dev() { return devTuning; }

    // CPU load for the settings panel: share of the real-time budget one block took, smoothed.
    // Timed only while a panel holds it on, so a closed panel costs the audio thread nothing.
    void holdCpuMeter(bool on) { cpuMeterHolds.fetch_add(on ? 1 : -1, std::memory_order_relaxed); }
    double cpuLoad() const { return loadMeter.getLoadAsProportion(); }

private:
    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void configure();  // rebuilds circuits and oversampling; never on the audio thread while it runs
    void resetSmoothers(double circuitRate, double q, double range, double knob);
    void devPartsSettled();
    void setActiveModel(const wah::WahModel& m);
    const wah::WahModel* modelFromState() const;

    // processBlock's steps
    void updateTargets();
    void meterInput(const juce::AudioBuffer<float>& buffer, int channels, int numSamples);
    AutoWah::Settings autoSettings() const;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels, double pedalTarget, bool autoOn);
    void mixOutput(juce::AudioBuffer<float>& buffer, int channels, int numSamples);

    params::Values values;  // after apvts
    PedalSetup pedalSetup;
    DevTuning devTuning;

    static constexpr const char* kModelProperty = "model";
    const wah::WahModel* activeModel = wah::models::all()[0];  // message thread
    std::atomic<bool> needsConfigure{false};
    wah::PartValues builtParts{};  // what the engines were built with

    // What configure() builds (under configLock) and processBlock runs.
    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    std::array<wah::Wah, 2> engines;
    bool secondEngineStale = false;  // channel 2 skipped while it equalled channel 1
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int osFactorLog2 = 0;
    double pedalCoeff = 0.0, autoCoeff = 0.0;
    double smoothedPedal = 0.5;
    AutoWah autoWah;
    DryDelay dryDelay;
    juce::SmoothedValue<float> wetMix, levelGain;  // wah on/off crossfade; level and boost
    juce::SmoothedValue<double> qSmooth, rangeSmooth, knobSmooth;
    juce::SmoothedValue<double> inScale, outScale;
    double modelTrim = 1.0;  // WahModel::levelTrimDb as a gain
    wah::WahModel curveModel = *wah::models::all()[0];  // the pedal curve's model (DevTuning::tuned)
    bool curveStale = true;
    wah::ResponseCurve curve;  // pedal -> pot for the current model and response

    std::atomic<float> inPeak{0.0f}, outPeak{0.0f};
    std::atomic<float> effectivePedal{0.5f};
    juce::AudioProcessLoadMeasurer loadMeter;
    std::atomic<int> cpuMeterHolds{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WahLabProcessor)
};
