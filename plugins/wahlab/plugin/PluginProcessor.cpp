#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "PluginEditor.h"

namespace {
// MIDI pedals send 128 steps at most (cheap ones far fewer); 15 ms glides between
// steps without making the wah feel slow.
constexpr double kPedalSmoothingSeconds = 0.015;
constexpr double kAutoSmoothingSeconds = 0.002;  // the auto-wah: smooth already, but glides in and out
constexpr int kPedalUpdateInterval = 8;  // oversampled samples between pot updates
}  // namespace

WahLabProcessor::WahLabProcessor()
    : CircuitLab("WahLab", params::createLayout(), describe(wah::models::all()), params::id::wahOn,
                 params::id::pedal),
      values(apvts),
      devTuning(apvts.state, tweaks()) {
    devTuning.onStateChanged = [this] { stateChanged(); };
}

WahLabProcessor::~WahLabProcessor() { devTuning.shutdown(); }

void WahLabProcessor::setModel(const wah::WahModel& m) {
    const auto all = wah::models::all();
    const auto it = std::find(all.begin(), all.end(), &m);
    if (it != all.end()) setModel((int)(it - all.begin()));
}

juce::NamedValueSet WahLabProcessor::gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const {
    const auto* m = wah::models::find(modelId.toStdString());
    return m != nullptr ? DevTuning::valuesIn(*m, changed) : juce::NamedValueSet();
}

juce::StringArray WahLabProcessor::playingParameterIds() const { return {params::id::pedal}; }

// The tuned model for the pedal curve, and the readout once the Guts panel has had one or a value
// differs (with the peak table that goes with the parts).
void WahLabProcessor::gutsChanged() {
    devTuning.setModel(model());
    devTuning.refresh();
    if (devTuning.anyChanged() || devTuning.readout().valid) devTuning.measure();
}

void WahLabProcessor::buildCircuit(double circuitRate, const std::vector<double>& partValues) {
    const wah::WahModel& m = model();
    wah::PartValues parts{};
    std::copy_n(partValues.begin(), std::min(partValues.size(), parts.size()), parts.begin());
    builtQ = values.q->load();
    builtRange = values.range->load();
    builtKnob = values.contour->load();
    const wah::WahConfig cfg{.source = sourceChoice(), .parts = parts};
    fresh = {};
    for (auto& e : fresh) {
        e.prepare(m, circuitRate, cfg);
        e.setControls(wah::pedalToPot(m, response(), effectivePedal.load(std::memory_order_relaxed)), builtQ,
                      builtRange, builtKnob);
    }
}

// Every smoothed value from where the engines were built.
void WahLabProcessor::startCircuit(std::unique_ptr<juce::dsp::Oversampling<float>> os, double circuitRate) {
    osFactor = (int)os->getOversamplingFactor();
    circuit.set(std::move(fresh), std::move(os));
    curveModel = devTuning.tuned();
    curveStale = true;
    pedalCoeff = 1.0 - std::exp(-1.0 / (kPedalSmoothingSeconds * circuitRate));
    autoCoeff = 1.0 - std::exp(-1.0 / (kAutoSmoothingSeconds * circuitRate));
    outScale.reset(circuitRate, 0.02);
    outScale.setCurrentAndTargetValue(levelTrim() / driveGain());
    qSmooth.reset(circuitRate, 0.03);
    qSmooth.setCurrentAndTargetValue(builtQ);
    knobSmooth.reset(circuitRate, 0.03);
    knobSmooth.setCurrentAndTargetValue(builtKnob);
    rangeSmooth.reset(circuitRate, 0.03);
    rangeSmooth.setCurrentAndTargetValue(builtRange);
    autoWah.prepare(hostSampleRate(), juce::jmax(1, maxBlockSize()));
}

void WahLabProcessor::startBlock(double pedalPosition) {
    pedalTarget = pedalPosition;
    // Drive undone on the way out, so it drives the circuit harder without changing loudness, and
    // the model's level trim, so switching models keeps the loudness too.
    outScale.setTargetValue(levelTrim() / driveGain());
    qSmooth.setTargetValue((double)values.q->load());
    knobSmooth.setTargetValue((double)values.contour->load());
    rangeSmooth.setTargetValue((double)values.range->load());
}

// Level out, and the boost footswitch on top: after the wah, on the wah and the dry signal.
float WahLabProcessor::outputGain() const {
    const float boostDb = params::isOn(values.boost) ? values.boostDb->load() : 0.0f;
    return juce::Decibels::decibelsToGain(values.output->load() + boostDb);
}

AutoWah::Settings WahLabProcessor::autoSettings() const {
    const int mode = (int)values.autoMode->load();
    return {.mode = mode <= 0 ? AutoWah::Mode::Off : mode == 1 ? AutoWah::Mode::Envelope : AutoWah::Mode::Lfo,
            .depth = values.depth->load(),
            .sens = values.sens->load(),
            .attackMs = values.attack->load(),
            .releaseMs = values.release->load(),
            .rateHz = values.rate->load()};
}

// The circuit (StereoCircuit), the pedal moving it; the auto-wah follows the input.
void WahLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    const bool autoOn =
        autoWah.process(autoSettings(), buffer.getArrayOfReadPointers(), channels, buffer.getNumSamples());
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int n = (int)up.getNumSamples();

    if (devTuning.takeTuned(curveModel)) curveStale = true;  // the Guts panel moved the travel
    const auto resp = response();
    if (curveStale || !curve.matches(curveModel, resp)) {  // on change only
        curve.build(curveModel, resp);
        curveStale = false;
    }
    for (int s = 0; s < n; ++s) {
        // the auto-wah takes the pedal over
        if (autoOn) smoothedPedal += autoCoeff * ((double)autoWah.pedal(s / osFactor) - smoothedPedal);
        else smoothedPedal += pedalCoeff * (pedalTarget - smoothedPedal);
        const double pedalNow = smoothedPedal;
        const double qv = qSmooth.getNextValue(), rv = rangeSmooth.getNextValue(), kv = knobSmooth.getNextValue();
        if (s % kPedalUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(curve(pedalNow), qv, rv, kv);
        const double gin = nextDrive(), gout = outScale.getNextValue();
        for (int c = 0; c < active; ++c)
            up.setSample(c, s, asSample(circuit[c].process(up.getSample(c, s) * gin) * gout));
    }
    circuit.down(buffer, channels);
    effectivePedal.store((float)smoothedPedal, std::memory_order_relaxed);
}

double WahLabProcessor::displayPeakHz() const {
    const auto& m = tunedModel();
    return m.peakHzAt(wah::pedalToPot(m, response(), getEffectivePedal())) * rangeShift();
}

double WahLabProcessor::rangeShift() const {
    // Range moves the sweep by about that interval (wah::Wah::setVoicing), within the model's limit
    return std::pow(2.0, std::max((double)values.range->load(), model().rangeMin) / 12.0);
}

juce::AudioProcessorEditor* WahLabProcessor::createEditor() { return new WahLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WahLabProcessor(); }
