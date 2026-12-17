// What every lab's processor has, whatever its circuit: mono or stereo, the same in and out; its
// parameters (apvts), saved with the project together with what else the lab keeps in their
// tree, such as the model's id; no programs; the meters its editor shows; its presets and A/B
// slots (Presets.h, AbSlots.h). The lab adds its circuit (prepareToPlay, processBlock), the
// editor, its models and its factory presets.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

#include "CpuMeter.h"
#include "DevBuild.h"
#include "PeakMeter.h"
#include "Presets.h"

class LabProcessor : public juce::AudioProcessor {
public:
    // `stateType`: the name of the state's tree (and of the XML it is saved as).
    LabProcessor(const juce::Identifier& stateType, juce::AudioProcessorValueTreeState::ParameterLayout layout);

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    // The lab's own name, the release's also in a Dev build (DevBuild.h): it names the presets folder.
    const juce::String getName() const override { return PEDALLAB_LAB_NAME; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    // named: LV2 hosts list every program as a preset
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    // A saved project holds every Guts value of the model playing and of those with values
    // changed, the models' own too, so it sounds the same when a later version changes a model's
    // own; the state keeps only those that differ from the model's (changedGuts()).
    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;  // then stateRestored()

    juce::AudioProcessorValueTreeState apvts;

    // ---- what presets and A/B need of the lab (Presets.h, Sounds.h), message thread

    struct LabModel {
        juce::String id, name;
    };
    virtual std::vector<LabModel> labModels() const = 0;  // in menu order, the first the default
    virtual void selectModel(const juce::String& id) = 0;  // ignores an id the lab hasn't
    // Where the Guts values are kept, in the state and in a sound (Sounds.h): a "guts" child with
    // a node per model id, a property per value, named by its key (PartTweaks, WahLab's travel).
    inline static const juce::Identifier kGuts{"guts"};
    // The Guts values in effect for one of the lab's models, with `changed` (the model's node in
    // the state's kGuts child; invalid: none changed): every value, by its key in that node.
    // None for a model the lab hasn't.
    virtual juce::NamedValueSet gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const = 0;
    // The fewest values that give `values` for a model: those that differ from its own, as its
    // node in the state's kGuts child.
    juce::ValueTree changedGuts(const juce::String& modelId, const juce::NamedValueSet& values) const;
    // The same Guts values: the same keys, each value the same to a few parts in a million.
    static bool sameGuts(const juce::NamedValueSet& a, const juce::NamedValueSet& b);
    juce::String modelId() const;                          // the model in use
    juce::String modelName(const juce::String& id) const;  // one of labModels()'s; empty for none
    // Plays a sound's model with its Guts values: `guts` in the state, as those that differ from
    // the model's own (the other models' stay), then the model, or else the circuit rebuilt with
    // them. Nothing for a model the lab hasn't.
    void playModel(const juce::String& modelId, const juce::NamedValueSet& guts);
    // The state changed other than through a parameter: the host should save the project.
    void stateChanged();
    // A sound (a preset, an A/B slot) is every parameter but Quality and these: the setup that
    // goes with the player's rig (an expression pedal's), and the footswitches.
    virtual juce::StringArray setupParameterIds() const = 0;
    // Parameters in a sound that move while playing (a wah's pedal): moving them is no edit.
    virtual juce::StringArray playingParameterIds() const { return {}; }
    virtual std::vector<FactoryPreset> factoryPresets() const = 0;

    Presets& presets();

    CpuMeter& cpuMeter() { return cpu; }  // for the settings panel
    // The levels in and out (PeakMeter), for the display's meters.
    PeakMeter& inputMeter() { return inPeak; }
    PeakMeter& outputMeter() { return outPeak; }
    // The level in again, for matching DRIVE (DriveMatchPanel.h), which takes it at its own pace.
    PeakMeter& matchMeter() { return matchPeak; }

protected:
    // The model's id, saved in the state: not a parameter, as switching rebuilds the circuit,
    // and an id survives models being added or reordered. Empty if none was saved.
    juce::String savedModelId() const;
    void saveModelId(const char* id);  // and tells the host the project changed

    // The host restored a project: the model, and settings that rebuild the circuit, may have
    // changed.
    virtual void stateRestored() {}

    CpuMeter cpu;
    PeakMeter inPeak, outPeak, matchPeak;  // in: before DRIVE

private:
    std::unique_ptr<Presets> presetsOwned;  // made on first use: it asks the lab's overrides
};
