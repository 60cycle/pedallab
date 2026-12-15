// What every lab's processor has, whatever its circuit: mono or stereo, the same in and out; its
// parameters (apvts), saved with the project together with what else the lab keeps in their
// tree, such as the model's id; no programs; the meters its editor shows. The lab adds its
// circuit: prepareToPlay, processBlock and the editor.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "CpuMeter.h"
#include "PeakMeter.h"

class LabProcessor : public juce::AudioProcessor {
public:
    // `stateType`: the name of the state's tree (and of the XML it is saved as).
    LabProcessor(const juce::Identifier& stateType, juce::AudioProcessorValueTreeState::ParameterLayout layout);

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    // named: LV2 hosts list every program as a preset
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;  // then stateRestored()

    juce::AudioProcessorValueTreeState apvts;

    CpuMeter& cpuMeter() { return cpu; }  // for the settings panel
    // The levels in and out (PeakMeter), for the display's meters.
    PeakMeter& inputMeter() { return inPeak; }
    PeakMeter& outputMeter() { return outPeak; }

protected:
    // The model's id, saved in the state: not a parameter, as switching rebuilds the circuit,
    // and an id survives models being added or reordered. Empty if none was saved.
    juce::String savedModelId() const;
    void saveModelId(const char* id);  // and tells the host the project changed

    // The state changed other than through a parameter: the host should save the project.
    void stateChanged();
    // The host restored a project: the model, and settings that rebuild the circuit, may have
    // changed.
    virtual void stateRestored() {}

    CpuMeter cpu;
    PeakMeter inPeak, outPeak;
};
