// FuzzLab's processor: a fuzz model (ModelLab), the guitar's volume knob in front of it, and a DC
// blocker after it.
#pragma once

#include <array>
#include <atomic>

#include "Fuzz.h"
#include "ModelLab.h"
#include "Parameters.h"
#include "models/Models.h"

class FuzzLabProcessor : public ModelLab<fuzz::FuzzModel, fuzz::Fuzz> {
public:
    FuzzLabProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    juce::StringArray setupParameterIds() const override { return {params::id::fuzzOn}; }  // the footswitch
    // the guitar's volume knob: rolled back and forth while playing
    juce::StringArray playingParameterIds() const override { return {params::id::guitarVolume}; }
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp

private:
    void startEngine(fuzz::Fuzz& e, const fuzz::FuzzModel& m, const Rotations& knobs) override;
    void startRun(double circuitRate) override;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels) override;

    std::atomic<float>* guitarVolume;
    juce::SmoothedValue<double> guitarSmooth;
    // The circuit's output through a DC blocker, as through an amp's coupling capacitor: the
    // Octavia's rectifier has none of its own. y = x - x1 + pole y1, per channel.
    double dcPole = 0.0;
    std::array<double, 2> dcX{}, dcY{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FuzzLabProcessor)
};
