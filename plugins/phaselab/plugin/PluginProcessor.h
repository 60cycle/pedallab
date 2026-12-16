// PhaseLab's processor: a phaser model (ModelLab), its Mode switch, the speed pedal (ModelLab's
// expression pedal, which is the SPEED knob), and the sweep the display shows.
#pragma once

#include <atomic>

#include "ModelLab.h"
#include "Parameters.h"
#include "Phaser.h"
#include "SweepMeter.h"
#include "models/Models.h"

class PhaseLabProcessor : public ModelLab<phase::PhaseModel, phase::Phaser> {
public:
    PhaseLabProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    // The footswitch, and the speed pedal's setup, go with the player's rig (where the pedal is,
    // SPEED, is the sound).
    juce::StringArray setupParameterIds() const override {
        auto ids = params::pedalSetupIds();
        ids.add(params::id::phaseOn);
        return ids;
    }
    std::vector<FactoryPreset> factoryPresets() const override;  // FactoryPresets.cpp

    const SweepMeter& sweep() const { return sweepMeter; }

private:
    void startEngine(phase::Phaser& e, const phase::PhaseModel& m, const Rotations& knobs) override;
    void startRun(double circuitRate) override;
    void runCircuit(juce::AudioBuffer<float>& buffer, int channels) override;
    int modeNow() const { return params::isOn(mode) ? 1 : 0; }

    std::atomic<float>* mode;
    SweepMeter sweepMeter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseLabProcessor)
};
