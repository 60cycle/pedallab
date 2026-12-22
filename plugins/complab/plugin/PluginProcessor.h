// CompLab's processor: a compressor model (ModelLab), and the gain reduction the display shows.
#pragma once

#include <atomic>

#include "Comp.h"
#include "ModelLab.h"
#include "Parameters.h"
#include "models/Models.h"

class CompLabProcessor : public ModelLab<comp::CompModel, comp::Comp> {
public:
    CompLabProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp

    // How far the gain is below the gain at rest (dB, 0 or more), after the last block: the
    // louder channel's.
    float reductionDb() const { return reduction.load(std::memory_order_relaxed); }

private:
    void startEngine(comp::Comp& e, const comp::CompModel& m, const Rotations& knobs) override;
    void startRun(double circuitRate) override;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels) override;

    std::atomic<float> reduction{0.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CompLabProcessor)
};
