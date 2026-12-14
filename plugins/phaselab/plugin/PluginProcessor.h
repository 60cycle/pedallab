#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <mutex>

#include "Bypass.h"
#include "LabProcessor.h"
#include "Parameters.h"
#include "PartTweaks.h"
#include "Phaser.h"
#include "StereoCircuit.h"
#include "models/Models.h"

// The LFO's sweep as the display shows it: where the control voltage is within its swing, and
// the rate, from the time between its upward crossings of the swing's middle. Audio thread,
// but for the two values it publishes.
class SweepMeter {
public:
    void prepare(double sampleRate);
    void feed(double v);  // a sample of what the sweep follows (Phaser::sweepSignal)
    void publish();           // once a block: position() and hz() for the editor

    float position() const { return shownPosition.load(); }  // 0..1, the bottom of the swing to its top
    float hz() const { return shownHz.load(); }               // 0 until a whole cycle has passed

private:
    double fs = 48000.0;
    long long n = 0, lastRise = -1;
    double cycleLo = 0.0, cycleHi = 0.0;  // since the last rise
    double swingLo = 0.0, swingHi = 0.0;  // the last whole cycle's (until there is one, all so far)
    bool haveCycle = false, above = false;
    double rate = 0.0, last = 0.0;
    std::atomic<float> shownPosition{0.5f}, shownHz{0.0f};
};

class PhaseLabProcessor : public LabProcessor,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::AsyncUpdater {
public:
    PhaseLabProcessor();
    ~PhaseLabProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 0.1; }

    // The phaser model (saved by id, LabProcessor). Message thread only.
    const phase::PhaseModel& model() const { return *activeModel; }
    void setModel(const phase::PhaseModel& m);

    // The Guts panel's part values for the current model, and the DC bias they give. Message
    // thread.
    PartTweaks& tweaks() { return partTweaks; }
    juce::String biasText() const;

    const SweepMeter& sweep() const { return sweepMeter; }

private:
    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void stateRestored() override;
    void configure();  // rebuilds circuits and oversampling; never on the audio thread while it runs
    const phase::PhaseModel& modelFromState() const;
    void setActive(const phase::PhaseModel& m);  // the model in use (and the Guts panel's)
    void measureBias();
    phase::PartValues parts() const { return partTweaks.values<phase::kMaxParts>(); }
    std::array<double, phase::kMaxKnobs> knobTargets() const;
    int modeNow() const { return params::isOn(values.mode) ? 1 : 0; }
    float outputGain() const;

    void runCircuit(juce::AudioBuffer<float>& buffer, int channels);

    params::Values values;   // after apvts
    PartTweaks partTweaks;  // after apvts: its values live in the state
    phase::Bias bias{};
    bool biasValid = false;

    const phase::PhaseModel* activeModel = phase::models::all()[0];  // message thread
    std::atomic<bool> needsConfigure{false};

    // What configure() builds (under configLock) and processBlock runs.
    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    StereoCircuit<phase::Phaser> circuit;
    Bypass bypass;
    std::array<juce::SmoothedValue<double>, phase::kMaxKnobs> knobSmooth;
    juce::SmoothedValue<double> inScale;
    double modelTrim = 1.0;  // PhaseModel::levelTrimDb as a gain
    int builtMode = 0;
    phase::PartValues builtParts{};  // what the engines were built with
    SweepMeter sweepMeter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseLabProcessor)
};
