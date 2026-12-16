// What FuzzLab's and PhaseLab's processors are: a lab (CircuitLab) whose circuit is an Engine per
// channel (StereoCircuit) and whose knobs are parameters by role, so automation keeps its meaning
// across models. The Guts panel's readout is the DC bias the part values give.
//
// A lab can give one knob an expression pedal (PedalSetup.h; its layout then has the pedal's
// parameters): the pedal takes that knob from where it is set (heel) to full (toe), so rocking it
// is no edit to the sound, as the wah's pedal is none.
//
// The lab says how a new engine starts (startEngine) and runs the engines (runCircuit).
//
// Model: an id, a name, knobs (pedal::KnobSpec, core/dsp/Model.h), levelTrimDb, and its part
// values (parts, numParts(), defaultParts()). Engine: copyable; prepare(model, rate, config) with
// a pedal::EngineConfig (core/dsp/Source.h), which throws where the part values give no DC
// operating point; bias(): its probes (pedal::BiasPoint) at the operating point it found.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <span>
#include <tuple>
#include <type_traits>
#include <vector>

#include "CircuitLab.h"
#include "StereoCircuit.h"

template <typename Model, typename Engine>
class ModelLab : public CircuitLab {
public:
    static constexpr size_t kKnobs = std::tuple_size_v<decltype(Model::knobs)>;
    using Rotations = std::array<double, kKnobs>;  // the knobs, 0..1, by role
    using Parts = decltype(std::declval<const Model&>().defaultParts());

    double getTailLengthSeconds() const override { return 0.1; }

    // The model, one of the lab's (in menu order). Message thread only.
    const Model& model() const { return *models[(size_t)modelIndex()]; }
    using CircuitLab::setModel;
    void setModel(const Model& m) {
        const auto it = std::find(models.begin(), models.end(), &m);
        if (it != models.end()) setModel((int)(it - models.begin()));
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

    // The DC bias the Guts panel's part values give, as the panel shows it: the probes' voltages,
    // or that the circuit has no operating point with these values.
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
    // pedal is, heel 0 to toe full, -1 for no pedal.
    ModelLab(const juce::Identifier& stateType, juce::AudioProcessorValueTreeState::ParameterLayout layout,
             std::span<const Model* const> list, const std::array<const char*, kKnobs>& knobParamIds, const char* onId,
             int pedalKnob = -1)
        : CircuitLab(stateType, std::move(layout), describe(list), onId,
                     pedalKnob >= 0 ? knobParamIds[(size_t)pedalKnob] : nullptr),
          models(list),
          knobIds(knobParamIds) {
        for (size_t i = 0; i < kKnobs; ++i) knobParams[i] = apvts.getRawParameterValue(knobIds[i]);
        measureBias();
    }

    // ---- what the lab provides: runCircuit (CircuitLab), with nextKnobs(), nextDrive() and
    // toSample() for each oversampled sample, and

    // A new engine for model m, before it is prepared: its pots where `knobs` turn them, and
    // whatever else of the lab's controls it starts with.
    virtual void startEngine(Engine& e, const Model& m, const Rotations& knobs) = 0;
    // The new engines are in (under the lock): the lab's own state for running them, at
    // `circuitRate` (the host's, oversampled).
    virtual void startRun(double circuitRate) { juce::ignoreUnused(circuitRate); }

    // ---- for the lab

    static constexpr int kControlUpdateInterval = 8;  // oversampled samples between pot updates
    static constexpr double kKnobSmoothingSeconds = 0.03;

    // Once per oversampled sample: the knobs, smoothed.
    Rotations nextKnobs() {
        Rotations k{};
        for (size_t i = 0; i < kKnobs; ++i) k[i] = knobSmooth[i].getNextValue();
        return k;
    }
    // An engine's output in volts as a sample, with the model's level trim (asSample).
    float toSample(double volts) const { return asSample(volts * levelTrim()); }

    StereoCircuit<Engine> circuit;  // what startCircuit puts in and processBlock runs

private:
    void gutsChanged() override {  // not on a Source or Quality change: the bias uses neither
        if (&model() != biasModel || parts() != biasParts) measureBias();
    }

    void buildCircuit(double circuitRate, const std::vector<double>& partValues) override {
        const Model& m = model();
        builtKnobs = knobTargets();
        Parts p{};
        std::copy_n(partValues.begin(), std::min(partValues.size(), p.size()), p.begin());
        fresh = {};
        for (auto& e : fresh) {
            startEngine(e, m, builtKnobs);  // starts at these knobs' operating point
            e.prepare(m, circuitRate, {.source = sourceChoice(), .parts = p});
        }
    }

    void startCircuit(std::unique_ptr<juce::dsp::Oversampling<float>> os, double circuitRate) override {
        circuit.set(std::move(fresh), std::move(os));
        for (size_t i = 0; i < kKnobs; ++i) {
            knobSmooth[i].reset(circuitRate, kKnobSmoothingSeconds);
            knobSmooth[i].setCurrentAndTargetValue(builtKnobs[i]);
        }
        startRun(circuitRate);
    }

    void startBlock(double) override {  // a pedal has turned its knob already
        const Rotations k = knobTargets();
        for (size_t i = 0; i < kKnobs; ++i) knobSmooth[i].setTargetValue(k[i]);
    }

    Parts parts() const { return tweaks().values<std::tuple_size_v<Parts>>(); }  // in effect

    // The DC solve of the circuit alone (a line source): well under a millisecond.
    void measureBias() {
        biasModel = &model();
        biasParts = parts();
        try {
            Engine e;
            e.prepare(model(), 48000.0, {.source = pedal::Source::Line, .parts = biasParts});
            bias = e.bias();
            biasValid = true;
        } catch (const std::exception&) {
            bias = {};
            biasValid = false;
        }
    }

    // The knobs as set (the pedal's too: it is one).
    Rotations knobTargets() const {
        Rotations k{};
        for (size_t i = 0; i < kKnobs; ++i) k[i] = knobParams[i]->load();
        return k;
    }

    const std::span<const Model* const> models;
    const std::array<const char*, kKnobs> knobIds;
    std::remove_cvref_t<decltype(std::declval<const Engine&>().bias())> bias{};
    bool biasValid = false;
    const Model* biasModel = nullptr;  // what the bias is for
    Parts biasParts{};
    std::array<std::atomic<float>*, kKnobs> knobParams{};

    std::array<Engine, 2> fresh;  // buildCircuit's, until startCircuit
    Rotations builtKnobs{};       // the knobs they were built at
    std::array<juce::SmoothedValue<double>, kKnobs> knobSmooth;
};
