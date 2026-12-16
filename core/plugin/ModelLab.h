// What FuzzLab's and PhaseLab's processors are: a pedal that is one of the lab's models, its
// circuit run by an Engine per channel (StereoCircuit), oversampled, behind the footswitch and
// before the output level (Bypass). The model is saved by id (LabProcessor); its part values are
// the Guts panel's (PartTweaks), with the DC bias they give. Its knobs are parameters by role, so
// automation keeps its meaning across models.
//
// A lab can give one knob an expression pedal (PedalSetup.h; its layout then has the pedal's
// parameters): the pedal takes that knob from where it is set (heel) to full (toe), so rocking it
// is no edit to the sound, as the wah's pedal is none.
//
// The engines are rebuilt off the audio thread when the host prepares the plugin, a model is
// chosen, Source or Quality changes, the part values settle, or the host restores a project. The
// lab says how a new engine starts (startEngine) and runs the engines (runCircuit).
//
// Model: an id, a name, knobs (a name each, nullptr for none), levelTrimDb, and its part values
// (parts, numParts(), defaultParts()). Engine: copyable; prepare(model, rate, config) with a
// config's source and parts, which throws where the part values give no DC operating point;
// bias(): its probes (a name, nullptr for none, and volts) at the operating point it found.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <span>
#include <tuple>
#include <type_traits>

#include "Bypass.h"
#include "LabParameters.h"
#include "LabProcessor.h"
#include "PartTweaks.h"
#include "PedalSetup.h"
#include "StereoCircuit.h"

template <typename Model, typename Engine>
class ModelLab : public LabProcessor,
                 private juce::AudioProcessorValueTreeState::Listener,
                 private juce::AsyncUpdater {
public:
    static constexpr size_t kKnobs = std::tuple_size_v<decltype(Model::knobs)>;
    using Rotations = std::array<double, kKnobs>;  // the knobs, 0..1, by role
    using Parts = decltype(std::declval<const Model&>().defaultParts());

    ~ModelLab() override {
        cancelPendingUpdate();
        apvts.removeParameterListener(params::id::source, this);
        apvts.removeParameterListener(params::id::quality, this);
    }

    void prepareToPlay(double sampleRate, int samplesPerBlock) override {
        hostRate = sampleRate;
        maxBlock = samplesPerBlock;
        numChannels = juce::jmin(2, getTotalNumOutputChannels());
        cpu.prepare(sampleRate, samplesPerBlock);
        configure();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const CpuMeter::Block timed(cpu, buffer.getNumSamples());
        std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
        if (!lock.owns_lock() || !circuit.ready()) {
            buffer.clear();
            return;
        }
        if (pedalSetup != nullptr) {
            pedalAt.store(pedalSetup->readBlock(midi), std::memory_order_relaxed);
            if (pedalSetup->hasSomethingToSave()) triggerAsyncUpdate();  // into parameters, on the message thread
        }
        const Rotations k = knobTargets();
        for (size_t i = 0; i < kKnobs; ++i) knobSmooth[i].setTargetValue(k[i]);
        inScale.setTargetValue(driveGain());
        bypass.setTargets(params::isOn(on), outputGain());

        const int channels = juce::jmin(numChannels, buffer.getNumChannels());
        const int numSamples = buffer.getNumSamples();
        inPeak.raise(buffer, channels, numSamples);
        bypass.takeDry(buffer, channels, numSamples);
        runCircuit(buffer, channels);
        outPeak.raise(bypass.mix(buffer, channels, numSamples));
    }
    using AudioProcessor::processBlock;
    bool acceptsMidi() const override { return pedalSetup != nullptr; }  // the expression pedal
    double getTailLengthSeconds() const override { return 0.1; }

    // The model, one of the lab's (in menu order). Message thread only.
    const Model& model() const { return *activeModel; }
    int modelIndex() const { return (int)(std::find(models.begin(), models.end(), activeModel) - models.begin()); }
    juce::StringArray modelNames() const {
        juce::StringArray names;
        for (const Model* m : models) names.add(juce::String::fromUTF8(m->name));
        return names;
    }
    void setModel(const Model& m) {
        if (&m == activeModel) return;
        saveModelId(m.id);
        if (hostRate > 0.0) configure();
        else setActive(m);
    }
    void setModel(int index) {
        if (index >= 0 && index < (int)models.size()) setModel(*models[(size_t)index]);
    }
    std::vector<LabModel> labModels() const override {
        std::vector<LabModel> out;
        for (const Model* m : models) out.push_back({m->id, juce::String::fromUTF8(m->name)});
        return out;
    }
    void selectModel(const juce::String& id) override {
        for (const Model* m : models)
            if (id == m->id) setModel(*m);
    }
    juce::NamedValueSet gutsValues(const juce::String& id, const juce::ValueTree& changed) const override {
        for (const Model* m : models)
            if (id == m->id) return PartTweaks::valuesIn(std::span(m->parts.data(), (size_t)m->numParts()), changed);
        return {};
    }
    // A model knob can have an empty slot (name == nullptr). Shared controls like
    // Drive have no model slot at all and keep their printed label.
    using Knob = typename decltype(Model::knobs)::value_type;
    const Knob* knobFor(const juce::String& paramId) const {
        for (size_t i = 0; i < kKnobs; ++i)
            if (paramId == knobIds[i]) return &model().knobs[i];
        return nullptr;
    }
    bool knobAvailable(const juce::String& paramId) const {
        const auto* knob = knobFor(paramId);
        return knob == nullptr || knob->name != nullptr;
    }

    // The expression pedal's setup (the settings panel), if the lab has one. Message thread.
    PedalSetup* pedal() { return pedalSetup.get(); }
    // Where the pedal is as it plays (the screen, automation, MIDI), 0 = heel: the editor's treadle.
    float pedalPosition() const { return (float)pedalAt.load(std::memory_order_relaxed); }

    // The Guts panel's part values for the current model. Message thread.
    PartTweaks& tweaks() { return partTweaks; }
    // The DC bias they give, as the panel shows it: the probes' voltages, or that the circuit has
    // no operating point with these values.
    juce::String biasText() const {
        if (!biasValid) return "no DC operating point with these values";
        juce::StringArray parts;
        for (const auto& b : bias)
            if (b.name != nullptr) parts.add(juce::String(b.name) + " " + juce::String(b.volts, 2) + " V");
        return parts.joinIntoString("   ");
    }

protected:
    // `list`: the models in menu order, the first the default. `knobParamIds`: the knobs'
    // parameter IDs by role; `onId`: the footswitch's; `pedalKnob`: the knob (by role) the expression
    // pedal takes to full, -1 for no pedal.
    ModelLab(const juce::Identifier& stateType, juce::AudioProcessorValueTreeState::ParameterLayout layout,
             std::span<const Model* const> list, const std::array<const char*, kKnobs>& knobParamIds, const char* onId,
             int pedalKnob = -1)
        : LabProcessor(stateType, std::move(layout)),
          models(list),
          knobIds(knobParamIds),
          activeModel(list[0]),
          partTweaks(apvts.state),
          source(apvts.getRawParameterValue(params::id::source)),
          drive(apvts.getRawParameterValue(params::id::drive)),
          output(apvts.getRawParameterValue(params::id::output)),
          quality(apvts.getRawParameterValue(params::id::quality)),
          on(apvts.getRawParameterValue(onId)),
          pedalSetup(pedalKnob >= 0 ? std::make_unique<PedalSetup>(apvts) : nullptr),
          pedalOn(pedalKnob) {
        for (size_t i = 0; i < kKnobs; ++i) knobParams[i] = apvts.getRawParameterValue(knobIds[i]);
        if (pedalSetup != nullptr) pedalAt.store(apvts.getRawParameterValue(params::id::pedal)->load());
        partTweaks.onSettled = [this] {
            measureBias();
            if (parts() != builtParts && hostRate > 0.0) configure();
        };
        partTweaks.onStateChanged = [this] { stateChanged(); };
        setActive(*activeModel);
        apvts.addParameterListener(params::id::source, this);
        apvts.addParameterListener(params::id::quality, this);
    }

    // ---- what the lab provides

    // A new engine for model m, before it is prepared: its pots where `knobs` turn them, and
    // whatever else of the lab's controls it starts with.
    virtual void startEngine(Engine& e, const Model& m, const Rotations& knobs) = 0;
    // The engines on the buffer's first `channels` channels: circuit.up(), each oversampled sample
    // through circuit[c] (nextKnobs(), nextDrive(), toSample()), circuit.down().
    virtual void runCircuit(juce::AudioBuffer<float>& buffer, int channels) = 0;
    // The new engines are in (under the lock): the lab's own state for running them, at
    // `circuitRate` (the host's, oversampled).
    virtual void startRun(double circuitRate) { juce::ignoreUnused(circuitRate); }

    // ---- for the lab

    static constexpr int kControlUpdateInterval = 8;  // oversampled samples between pot updates
    static constexpr double kKnobSmoothingSeconds = 0.03;

    double hostSampleRate() const { return hostRate; }
    // Once per oversampled sample: the knobs, smoothed, and the volts at digital full scale.
    Rotations nextKnobs() {
        Rotations k{};
        for (size_t i = 0; i < kKnobs; ++i) k[i] = knobSmooth[i].getNextValue();
        return k;
    }
    double nextDrive() { return inScale.getNextValue(); }
    // An engine's output in volts as a sample (1 V = full scale), with the model's level trim: 0
    // where it is not finite, and held within +-8.
    float toSample(double volts) const {
        double y = volts * modelTrim;
        if (!std::isfinite(y)) y = 0.0;
        return (float)juce::jlimit(-8.0, 8.0, y);
    }

    StereoCircuit<Engine> circuit;  // what configure() builds (under configLock) and processBlock runs

private:
    void parameterChanged(const juce::String&, float) override {
        needsConfigure.store(true);
        triggerAsyncUpdate();
    }
    void stateRestored() override {
        if (pedalSetup != nullptr) pedalSetup->stateRestored();
        needsConfigure.store(true);  // the model may have changed
        triggerAsyncUpdate();
    }
    void handleAsyncUpdate() override {
        if (pedalSetup != nullptr) pedalSetup->save();  // what the pedal input worked out on its own
        if (needsConfigure.exchange(false)) {
            if (hostRate > 0.0) configure();
            else setActive(modelFromState());
        }
    }

    const Model& modelFromState() const {
        const juce::String id = savedModelId();
        for (const Model* m : models)
            if (id == m->id) return *m;
        return *models[0];  // new instance, or a model this build doesn't have
    }
    void setActive(const Model& m) {  // the model in use, and the Guts panel's
        activeModel = &m;
        partTweaks.setModel(m.id, m.name, std::span(m.parts.data(), (size_t)m.numParts()));
        measureBias();
    }
    Parts parts() const { return partTweaks.values<std::tuple_size_v<Parts>>(); }  // in effect

    // The DC solve of the circuit alone (a line source): well under a millisecond.
    void measureBias() {
        try {
            Engine e;
            e.prepare(*activeModel, 48000.0, {.source = pedal::Source::Line, .parts = parts()});
            bias = e.bias();
            biasValid = true;
        } catch (const std::exception&) {
            bias = {};
            biasValid = false;
        }
    }

    // The knobs as set, and the pedal's from there toward full.
    Rotations knobTargets() const {
        Rotations k{};
        for (size_t i = 0; i < kKnobs; ++i) k[i] = knobParams[i]->load();
        if (pedalOn >= 0) {
            auto& knob = k[(size_t)pedalOn];
            knob += pedalAt.load(std::memory_order_relaxed) * (1.0 - knob);
        }
        return k;
    }
    double driveGain() const { return juce::Decibels::decibelsToGain((double)drive->load()); }
    float outputGain() const { return juce::Decibels::decibelsToGain(output->load()); }

    // Rebuilds the engines and the oversampling; never on the audio thread while it runs.
    void configure() {
        auto os = makeOversampling(hostRate, params::isOn(quality), numChannels, maxBlock);
        const double circuitRate = hostRate * (double)os->getOversamplingFactor();
        const int osLatency = (int)std::lround(os->getLatencyInSamples());

        const Model& m = modelFromState();
        setActive(m);
        const Rotations k = knobTargets();
        Parts p = parts();
        std::array<Engine, 2> fresh;
        auto build = [&] {
            for (auto& e : fresh) {
                startEngine(e, m, k);  // starts at these knobs' operating point
                e.prepare(m, circuitRate, {.source = params::toSource((int)source->load()), .parts = p});
            }
        };
        try {
            build();
        } catch (const std::exception&) {  // Guts values with no DC operating point: the model's own
            p = m.defaultParts();
            build();
        }
        {
            std::lock_guard<std::mutex> lock(configLock);
            circuit.set(std::move(fresh), std::move(os));
            modelTrim = juce::Decibels::decibelsToGain(m.levelTrimDb);
            builtParts = p;
            for (size_t i = 0; i < kKnobs; ++i) {
                knobSmooth[i].reset(circuitRate, kKnobSmoothingSeconds);
                knobSmooth[i].setCurrentAndTargetValue(k[i]);
            }
            inScale.reset(circuitRate, 0.02);
            inScale.setCurrentAndTargetValue(driveGain());
            bypass.prepare(hostRate, numChannels, osLatency, maxBlock, params::isOn(on), outputGain());
            startRun(circuitRate);
        }
        setLatencySamples(osLatency);
    }

    const std::span<const Model* const> models;
    const std::array<const char*, kKnobs> knobIds;
    const Model* activeModel;  // message thread
    PartTweaks partTweaks;   // after apvts: its values live in the state
    std::remove_cvref_t<decltype(std::declval<const Engine&>().bias())> bias{};
    bool biasValid = false;
    std::atomic<bool> needsConfigure{false};

    std::atomic<float>* source;
    std::atomic<float>* drive;
    std::atomic<float>* output;
    std::atomic<float>* quality;
    std::atomic<float>* on;  // the footswitch
    std::array<std::atomic<float>*, kKnobs> knobParams{};
    std::unique_ptr<PedalSetup> pedalSetup;  // the expression pedal, if the lab has one
    const int pedalOn;                       // the knob it moves, by role
    std::atomic<double> pedalAt{0.0};        // where it is, 0 = heel: the audio thread's, from the start

    std::mutex configLock;
    double hostRate = 0.0;
    int maxBlock = 0;
    int numChannels = 0;
    Bypass bypass;
    std::array<juce::SmoothedValue<double>, kKnobs> knobSmooth;
    juce::SmoothedValue<double> inScale;
    double modelTrim = 1.0;  // Model::levelTrimDb as a gain
    Parts builtParts{};      // what the engines were built with
};
