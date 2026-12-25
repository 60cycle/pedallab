// SpringLab's processor: a spring reverb model (ModelLab) on one of the pans, and how hard the pan
// is driven, which the display shows.
#pragma once

#include <atomic>

#include "ModelLab.h"
#include "Parameters.h"
#include "Reverb.h"
#include "models/Models.h"

class SpringLabProcessor : public ModelLab<reverb::ReverbModel, reverb::Reverb> {
public:
    SpringLabProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp
    double getTailLengthSeconds() const override { return 4.0; }  // the longest pan's decay

    // The drive into the pan over the last block, in dB over what its coil is rated for
    // (reverb::kRatedAmpereTurns): the harder driven channel's.
    float panDriveDb() const { return panDrive.load(std::memory_order_relaxed); }
    // The pan the TANK knob is on, one of reverb::pans().
    int pan() const { return juce::roundToInt(tank->load()); }

private:
    void startEngine(reverb::Reverb& e, const reverb::ReverbModel& m, const Rotations& knobs) override;
    void startRun(double circuitRate) override;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels) override;

    std::atomic<float>* tank;
    std::atomic<float>* crash;
    bool crashed = false;  // crash, at the last block
    std::atomic<float> panDrive{-100.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpringLabProcessor)
};
