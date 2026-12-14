#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

#include "DryDelay.h"
#include "Fuzz.h"
#include "Parameters.h"
#include "models/Models.h"

class FuzzLabProcessor : public juce::AudioProcessor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater {
public:
    FuzzLabProcessor();
    ~FuzzLabProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;

    // Fuzz model. Saved by id in the plugin state (not a parameter: switching rebuilds the
    // circuit, and an id survives models being added or reordered). Message thread only.
    const fuzz::FuzzModel& model() const { return *activeModel; }
    void setModel(const fuzz::FuzzModel& m);
    // Called on the message thread after the model changed (the editor relabels its knobs).
    std::function<void()> onModelChanged;

    // Peak levels since the last call (linear, 1 = full scale), for the editor's meters.
    float takeInputPeak() { return inPeak.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() { return outPeak.exchange(0.0f, std::memory_order_relaxed); }

private:
    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void configure();  // rebuilds circuits and oversampling; never on the audio thread while it runs
    const fuzz::FuzzModel* modelFromState() const;
    std::array<double, fuzz::kMaxKnobs> knobTargets() const;

    void runCircuit(juce::AudioBuffer<float>& buffer, int channels);
    void mixOutput(juce::AudioBuffer<float>& buffer, int channels, int numSamples);

    params::Values values;  // after apvts

    static constexpr const char* kModelProperty = "model";
    const fuzz::FuzzModel* activeModel = fuzz::models::all()[0];  // message thread
    std::atomic<bool> needsConfigure{false};

    // What configure() builds (under configLock) and processBlock runs.
    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    std::array<fuzz::Fuzz, 2> engines;
    bool secondEngineStale = false;  // channel 2 skipped while it equalled channel 1
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    DryDelay dryDelay;
    juce::SmoothedValue<float> wetMix, levelGain;  // fuzz on/off crossfade; output level
    std::array<juce::SmoothedValue<double>, fuzz::kMaxKnobs> knobSmooth;
    juce::SmoothedValue<double> guitarSmooth, inScale;
    double modelTrim = 1.0;  // FuzzModel::levelTrimDb as a gain

    std::atomic<float> inPeak{0.0f}, outPeak{0.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabProcessor)
};
