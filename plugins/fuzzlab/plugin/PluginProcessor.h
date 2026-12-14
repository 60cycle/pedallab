#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <mutex>

#include "Bypass.h"
#include "DevTuning.h"
#include "Fuzz.h"
#include "LabProcessor.h"
#include "Parameters.h"
#include "StereoCircuit.h"
#include "models/Models.h"

class FuzzLabProcessor : public LabProcessor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater {
public:
    FuzzLabProcessor();
    ~FuzzLabProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 0.1; }

    // The fuzz model (saved by id, LabProcessor). Message thread only.
    const fuzz::FuzzModel& model() const { return *activeModel; }
    void setModel(const fuzz::FuzzModel& m);

    // The Guts panel's part values for the current model. Message thread.
    DevTuning& dev() { return devTuning; }

private:
    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void stateRestored() override;
    void configure();  // rebuilds circuits and oversampling; never on the audio thread while it runs
    const fuzz::FuzzModel& modelFromState() const;
    void setActive(const fuzz::FuzzModel& m);  // the model in use (and the Guts panel's)
    std::array<double, fuzz::kMaxKnobs> knobTargets() const;
    float outputGain() const;

    void runCircuit(juce::AudioBuffer<float>& buffer, int channels);

    params::Values values;  // after apvts
    DevTuning devTuning;    // after apvts: its tweaks live in the state

    const fuzz::FuzzModel* activeModel = fuzz::models::all()[0];  // message thread
    std::atomic<bool> needsConfigure{false};

    // What configure() builds (under configLock) and processBlock runs.
    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    StereoCircuit<fuzz::Fuzz> circuit;
    Bypass bypass;
    std::array<juce::SmoothedValue<double>, fuzz::kMaxKnobs> knobSmooth;
    juce::SmoothedValue<double> guitarSmooth, inScale;
    double modelTrim = 1.0;  // FuzzModel::levelTrimDb as a gain
    // The circuit's output through a DC blocker, as through an amp's coupling capacitor: the
    // Octavia's rectifier has none of its own. y = x - x1 + pole y1, per channel.
    double dcPole = 0.0;
    std::array<double, 2> dcX{}, dcY{};
    fuzz::PartValues builtParts{};  // what the engines were built with

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabProcessor)
};
