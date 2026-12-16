#include "PluginProcessor.h"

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
    : LabProcessor("WahLab", params::createLayout()),
      values(apvts),
      pedalSetup(apvts),
      partTweaks(apvts.state),
      devTuning(apvts.state, partTweaks) {
    partTweaks.onSettled = [this] { partsSettled(); };
    partTweaks.onStateChanged = [this] {
        stateChanged();
        devTuning.refresh();  // a taper that follows the parts follows at once
    };
    devTuning.onStateChanged = [this] { stateChanged(); };
    setActiveModel(*activeModel);
    apvts.addParameterListener(params::id::source, this);
    apvts.addParameterListener(params::id::quality, this);
}

WahLabProcessor::~WahLabProcessor() {
    devTuning.shutdown();
    cancelPendingUpdate();
    apvts.removeParameterListener(params::id::source, this);
    apvts.removeParameterListener(params::id::quality, this);
}

void WahLabProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    numChannels = juce::jmin(2, getTotalNumOutputChannels());
    cpu.prepare(sampleRate, samplesPerBlock);
    configure();
}

void WahLabProcessor::parameterChanged(const juce::String&, float) {
    needsConfigure.store(true);
    triggerAsyncUpdate();
}

void WahLabProcessor::stateRestored() {
    pedalSetup.stateRestored();
    needsConfigure.store(true);  // the model may have changed
    triggerAsyncUpdate();
}

void WahLabProcessor::handleAsyncUpdate() {
    if (needsConfigure.exchange(false)) {
        if (hostRate > 0.0) configure();
        else {  // restored before prepareToPlay: the saved model, for the editor and its Guts panel
            setActiveModel(modelFromState());
            devTuning.refresh();
        }
    }
    pedalSetup.save();  // what the pedal input worked out on its own
}

const wah::WahModel& WahLabProcessor::modelFromState() const {
    if (const auto* m = wah::models::find(savedModelId().toStdString())) return *m;
    return *wah::models::all()[0];  // new instance, or a model this build doesn't have
}

void WahLabProcessor::setActiveModel(const wah::WahModel& m) {
    activeModel = &m;
    partTweaks.setModel(m.id, m.name, std::span(m.parts.data(), (size_t)m.numParts()));
    devTuning.setModel(m);
}

void WahLabProcessor::setModel(const wah::WahModel& m) {
    if (&m == activeModel) return;
    saveModelId(m.id);
    if (hostRate > 0.0) configure();
    else {
        setActiveModel(m);
        devTuning.refresh();
    }
}

std::vector<LabProcessor::LabModel> WahLabProcessor::labModels() const {
    std::vector<LabModel> out;
    for (const auto* m : wah::models::all()) out.push_back({m->id, juce::String::fromUTF8(m->name)});
    return out;
}

void WahLabProcessor::selectModel(const juce::String& id) {
    if (const auto* m = wah::models::find(id.toStdString())) setModel(*m);
}

juce::NamedValueSet WahLabProcessor::gutsValues(const juce::String& modelId, const juce::ValueTree& changed) const {
    const auto* m = wah::models::find(modelId.toStdString());
    return m != nullptr ? DevTuning::valuesIn(*m, changed) : juce::NamedValueSet();
}

// The expression pedal's setup goes with the player's rig, not a sound.
juce::StringArray WahLabProcessor::setupParameterIds() const {
    auto ids = params::pedalSetupIds();
    ids.add(params::id::wahOn);
    return ids;
}

juce::StringArray WahLabProcessor::playingParameterIds() const { return {params::id::pedal}; }

void WahLabProcessor::partsSettled() {
    if (devTuning.parts() != builtParts && hostRate > 0.0) configure();  // also measures
    else devTuning.measure();
}

void WahLabProcessor::configure() {
    auto os = makeOversampling(hostRate, params::isOn(values.quality), numChannels, maxBlock);
    const int factor = (int)os->getOversamplingFactor();
    const double circuitRate = hostRate * factor;
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    const wah::WahModel& m = modelFromState();
    setActiveModel(m);
    wah::PartValues parts = devTuning.parts();
    std::array<wah::Wah, 2> fresh;
    const double q = values.q->load(), range = values.range->load(), knob = values.contour->load();
    auto build = [&] {
        const wah::WahConfig cfg{.source = params::toSource((int)values.source->load()), .parts = parts};
        for (auto& e : fresh) {
            e.prepare(m, circuitRate, cfg);
            e.setControls(wah::pedalToPot(m, response(), effectivePedal.load(std::memory_order_relaxed)), q, range,
                          knob);
        }
    };
    try {
        build();
    } catch (const std::exception&) {  // Guts values with no DC operating point: the model's own
        parts = m.defaultParts();
        build();
    }
    builtParts = parts;
    devTuning.refresh();

    {
        std::lock_guard<std::mutex> lock(configLock);
        circuit.set(std::move(fresh), std::move(os));
        curveModel = devTuning.tuned();
        curveStale = true;
        osFactor = factor;
        pedalCoeff = 1.0 - std::exp(-1.0 / (kPedalSmoothingSeconds * circuitRate));
        autoCoeff = 1.0 - std::exp(-1.0 / (kAutoSmoothingSeconds * circuitRate));
        modelTrim = juce::Decibels::decibelsToGain(m.levelTrimDb);
        resetSmoothers(circuitRate, q, range, knob);
        bypass.prepare(hostRate, numChannels, osLatency, maxBlock, isWahOn(), outputGain());
        autoWah.prepare(hostRate, juce::jmax(1, maxBlock));
    }
    setLatencySamples(osLatency);
    // the readout, and the peak table that goes with the parts
    if (devTuning.anyChanged() || devTuning.readout().valid) devTuning.measure();
}

// Every smoothed value from where its parameter is now (configure(), under configLock).
void WahLabProcessor::resetSmoothers(double circuitRate, double q, double range, double knob) {
    const double voltsFullScale = juce::Decibels::decibelsToGain((double)values.drive->load());
    inScale.reset(circuitRate, 0.02);
    inScale.setCurrentAndTargetValue(voltsFullScale);
    outScale.reset(circuitRate, 0.02);
    outScale.setCurrentAndTargetValue(modelTrim / voltsFullScale);
    qSmooth.reset(circuitRate, 0.03);
    qSmooth.setCurrentAndTargetValue(q);
    knobSmooth.reset(circuitRate, 0.03);
    knobSmooth.setCurrentAndTargetValue(knob);
    rangeSmooth.reset(circuitRate, 0.03);
    rangeSmooth.setCurrentAndTargetValue(range);
}

void WahLabProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Block timed(cpu, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || !circuit.ready()) {
        buffer.clear();
        return;
    }

    const double pedalTarget = pedalSetup.readBlock(midi);
    if (pedalSetup.hasSomethingToSave()) triggerAsyncUpdate();  // into parameters, on the message thread
    updateTargets();

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    inPreparedPieces(buffer, channels, maxBlock, [&](juce::AudioBuffer<float>& piece) {
        const int numSamples = piece.getNumSamples();
        inPeak.raise(piece, channels, numSamples);
        bypass.takeDry(piece, channels, numSamples);
        const bool autoOn = autoWah.process(autoSettings(), piece.getArrayOfReadPointers(), channels, numSamples);
        runCircuit(piece, channels, pedalTarget, autoOn);
        outPeak.raise(bypass.mix(piece, channels, numSamples));
    });
    effectivePedal.store((float)smoothedPedal, std::memory_order_relaxed);
}

void WahLabProcessor::updateTargets() {
    // Volts at digital full scale: drives the circuit harder without changing loudness. The
    // model's level trim on the way out, so switching models keeps the loudness too.
    const double voltsFullScale = juce::Decibels::decibelsToGain((double)values.drive->load());
    inScale.setTargetValue(voltsFullScale);
    outScale.setTargetValue(modelTrim / voltsFullScale);
    qSmooth.setTargetValue((double)values.q->load());
    knobSmooth.setTargetValue((double)values.contour->load());
    rangeSmooth.setTargetValue((double)values.range->load());
    bypass.setTargets(isWahOn(), outputGain());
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

// The circuit (StereoCircuit), the pedal moving it.
void WahLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels, double pedalTarget, bool autoOn) {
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
        const double gin = inScale.getNextValue(), gout = outScale.getNextValue();
        for (int c = 0; c < active; ++c) {
            double y = circuit[c].process(up.getSample(c, s) * gin) * gout;
            if (!std::isfinite(y)) y = 0.0;
            up.setSample(c, s, (float)juce::jlimit(-8.0, 8.0, y));
        }
    }
    circuit.down(buffer, channels);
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
