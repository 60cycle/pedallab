// EchoLab's processor: an analog echo model (ModelLab), its Mode switch, and the repeats under way,
// which the pedal's lamps and display show.
#pragma once

#include <atomic>

#include "Echo.h"
#include "EchoMeter.h"
#include "ModelLab.h"
#include "Parameters.h"
#include "models/Models.h"

class EchoLabProcessor : public ModelLab<echo::EchoModel, echo::Echo> {
public:
    EchoLabProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp
    // A dozen repeats of the longest delay. More of REPEATS go on for longer, or for good.
    double getTailLengthSeconds() const override { return 6.0; }

    const EchoMeter& echoes() const { return meter; }

private:
    void startEngine(echo::Echo& e, const echo::EchoModel& m, const Rotations& knobs) override;
    void startRun(double circuitRate) override;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels) override;
    int modeNow() const { return params::isOn(mode) ? 1 : 0; }

    std::atomic<float>* mode;
    EchoMeter meter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EchoLabProcessor)
};
