// What every lab's processor is, whatever its circuit: one of the lab's models, its circuit built
// for the host's rate (oversampled, by Quality) and the Source, behind the footswitch and before
// the output level (Bypass). Drive sets the volts at digital full scale; the model's level trim
// keeps the loudness across models. The model is saved by id (LabProcessor); its part values are
// the Guts panel's (PartTweaks). A lab can have an expression pedal (PedalSetup.h).
//
// The circuit is rebuilt off the audio thread when the host prepares the plugin, a model is
// chosen, Source or Quality changes, the part values settle, or the host restores a project: the
// lab builds its engines (buildCircuit; again with the model's own part values where the Guts
// panel's give no DC operating point), and they go in under the lock (startCircuit). Each block
// the lab sets its targets (startBlock) and runs its circuit on the host's buffer, in the pieces
// the oversampling was prepared for (runCircuit).
//
// ModelLab is FuzzLab's, PhaseLab's and CompLab's: knobs by role, an engine per channel. WahLab adds its
// pedal curve, the auto-wah and the Guts panel's pedal travel.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

#include "Bypass.h"
#include "LabParameters.h"
#include "LabProcessor.h"
#include "PartTweaks.h"
#include "PedalSetup.h"

class CircuitLab : public LabProcessor,
                   private juce::AudioProcessorValueTreeState::Listener,
                   private juce::AsyncUpdater {
public:
    ~CircuitLab() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) final;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) final;
    using AudioProcessor::processBlock;
    bool acceptsMidi() const override { return pedalSetup != nullptr; }  // the expression pedal

    // The model, one of the lab's (in menu order). Message thread only.
    int modelIndex() const { return current; }
    juce::StringArray modelNames() const;
    void setModel(int index);  // ignores one out of range
    std::vector<LabModel> labModels() const override;
    void selectModel(const juce::String& id) override;
    // Its part values, by their keys (a lab with Guts values of its own adds them).
    juce::NamedValueSet gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const override;
    // The footswitch and the expression pedal's setup go with the player's rig, not a sound (where
    // a pedal that turns a knob stands is the sound).
    juce::StringArray setupParameterIds() const override;

    bool isOn() const { return params::isOn(on); }  // the footswitch: on, or bypassed
    // The expression pedal's setup (the settings panel), if the lab has one. Message thread.
    PedalSetup* pedal() { return pedalSetup.get(); }
    // The Guts panel's part values for the current model. Message thread.
    PartTweaks& tweaks() { return partTweaks; }
    const PartTweaks& tweaks() const { return partTweaks; }

protected:
    // What this class needs of a model: what it is saved and shown by, its part values, and its
    // level trim.
    struct ModelInfo {
        const char* id;
        const char* name;
        std::span<const pedal::PartSpec> parts;
        double levelTrimDb;
    };
    // A lab's models (in menu order), each with id, name, parts, numParts() and levelTrimDb.
    template <typename Model>
    static std::vector<ModelInfo> describe(std::span<const Model* const> list) {
        std::vector<ModelInfo> out;
        for (const Model* m : list)
            out.push_back({m->id, m->name, std::span(m->parts.data(), (size_t)m->numParts()), m->levelTrimDb});
        return out;
    }

    // `models`: in menu order, the first the default. `onId`: the footswitch's parameter ID.
    // `pedalId`: what the expression pedal moves: the lab's Pedal parameter (params::id::pedal;
    // the lab reads the pedal's position each block: WahLab's wah), a knob it turns (that knob's ID:
    // PhaseLab's Speed), or nullptr for no pedal.
    CircuitLab(const juce::Identifier& stateType, juce::AudioProcessorValueTreeState::ParameterLayout layout,
               std::vector<ModelInfo> models, const char* onId, const char* pedalId);

    // ---- what the lab provides (on the message thread, unless said)

    // The model in use or its part values changed, or were set again (before the circuit is rebuilt
    // with them, if it is): what the lab works out from them, such as the Guts panel's readout.
    virtual void gutsChanged() = 0;
    // New engines for the model in use, at `circuitRate`, with Source and the lab's controls as
    // they are and these part values (in the model's order), not yet running. Throws where the
    // part values give no DC operating point.
    virtual void buildCircuit(double circuitRate, const std::vector<double>& parts) = 0;
    // Under the lock, the audio held off: the engines just built go in with the oversampling, and
    // the lab's smoothing starts where they were built. levelTrim() is already the new model's.
    virtual void startCircuit(std::unique_ptr<juce::dsp::Oversampling<float>> os, double circuitRate) = 0;
    // Audio thread, each block: the targets of the lab's controls. `pedalPosition`: the expression
    // pedal's for the block, 0 = heel (a pedal that turns a knob has turned it already).
    virtual void startBlock(double pedalPosition) = 0;
    // Audio thread: the circuit on the buffer's first `channels` channels, a piece of the block:
    // circuit.up(), each oversampled sample through the engines, circuit.down().
    virtual void runCircuit(juce::AudioBuffer<float>& buffer, int channels) = 0;
    // The level after the circuit, and of the dry signal with the footswitch off: Output's. A lab
    // may add its own (WahLab's boost).
    virtual float outputGain() const;

    // ---- for the lab

    double hostSampleRate() const { return hostRate; }
    int maxBlockSize() const { return maxBlock; }  // what prepareToPlay promised
    pedal::Source sourceChoice() const;            // Source, as the engines take it
    double driveGain() const;                      // Drive: volts at digital full scale
    // Audio thread, once per oversampled sample: driveGain(), smoothed.
    double nextDrive() { return inScale.getNextValue(); }
    // The model's level trim as a gain (startCircuit, and the audio thread).
    double levelTrim() const { return modelTrim; }
    // A circuit's output as a sample, in volts with the level applied (1 V = full scale): 0 where
    // it is not finite, and held within +-8.
    static float asSample(double y) {
        if (!std::isfinite(y)) y = 0.0;
        return (float)juce::jlimit(-8.0, 8.0, y);
    }

private:
    void parameterChanged(const juce::String&, float) override;  // Source or Quality: rebuild
    void stateRestored() override;
    void handleAsyncUpdate() override;
    int indexFromState() const;  // the saved model's; the first for none, or one this build hasn't
    void setActive(int index);   // the model in use, and the Guts panel's
    void partsSettled();
    // Rebuilds the engines and the oversampling; never on the audio thread while it runs.
    void configure();

    const std::vector<ModelInfo> models;
    const char* const footswitchId;
    int current = 0;        // the model in use (message thread)
    PartTweaks partTweaks;  // after apvts: its values live in the state
    std::atomic<bool> needsConfigure{false};

    std::atomic<float>* source;
    std::atomic<float>* drive;
    std::atomic<float>* output;
    std::atomic<float>* quality;
    std::atomic<float>* on;  // the footswitch
    std::unique_ptr<PedalSetup> pedalSetup;  // the expression pedal, if the lab has one
    std::vector<double> builtParts;  // the part values the engines were built with

    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    bool built = false;  // the engines are in (under configLock)
    // DRIVE matched as the instance was made (DriveMatch.h): an LV2 host takes DRIVE's default
    // until told, and JUCE's LV2 wrapper starts listening only after, so the first prepareToPlay
    // tells it (a project restored before then tells its own).
    bool matchUntold = false;
    Bypass bypass;
    juce::SmoothedValue<double> inScale;
    double modelTrim = 1.0;  // the model's levelTrimDb as a gain
};
