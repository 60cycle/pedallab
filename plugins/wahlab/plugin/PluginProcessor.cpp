#include "PluginProcessor.h"

#include <cmath>
#include <cstring>
#include <optional>

#include "PluginEditor.h"

namespace {
// MIDI pedals send 128 steps at most (cheap ones far fewer); 15 ms glides between
// steps without making the wah feel slow.
constexpr double kPedalSmoothingSeconds = 0.015;
constexpr double kAutoSmoothingSeconds = 0.002;  // the auto-wah: smooth already, but glides in and out
constexpr int kPedalUpdateInterval = 8;  // oversampled samples between pot updates
constexpr double kMixSeconds = 0.02;      // wah on/off crossfade

// Oversample until the circuit runs at >= 88.2 kHz (normal) or >= 176.4 kHz (high).
int oversamplingFactorLog2(double hostRate, bool high) {
    const double target = high ? 176000.0 : 88000.0;
    int factorLog2 = 0;
    while (hostRate * (1 << factorLog2) < target && factorLog2 < 3) ++factorLog2;
    return factorLog2;
}
}  // namespace

WahLabProcessor::WahLabProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "WahLab", params::createLayout()),
      values(apvts),
      pedalSetup(apvts, values),
      devTuning(apvts.state) {
    devTuning.onPartsSettled = [this] { devPartsSettled(); };
    devTuning.onStateChanged = [this] { updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); };
    apvts.addParameterListener(params::id::source, this);
    apvts.addParameterListener(params::id::quality, this);
}

WahLabProcessor::~WahLabProcessor() {
    devTuning.shutdown();
    cancelPendingUpdate();
    apvts.removeParameterListener(params::id::source, this);
    apvts.removeParameterListener(params::id::quality, this);
}

bool WahLabProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void WahLabProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    numChannels = juce::jmin(2, getTotalNumOutputChannels());
    loadMeter.reset(sampleRate, samplesPerBlock);
    configure();
}

void WahLabProcessor::parameterChanged(const juce::String&, float) {
    needsConfigure.store(true);
    triggerAsyncUpdate();
}

void WahLabProcessor::handleAsyncUpdate() {
    if (needsConfigure.exchange(false) && hostRate > 0.0) configure();
    pedalSetup.save();  // what the pedal input worked out on its own
}

const wah::WahModel* WahLabProcessor::modelFromState() const {
    const auto id = apvts.state.getProperty(kModelProperty).toString();
    if (const auto* m = wah::models::find(id.toStdString())) return m;
    return wah::models::all()[0];  // new instance, or a model this build doesn't have
}

void WahLabProcessor::setActiveModel(const wah::WahModel& m) {
    activeModel = &m;
    devTuning.setModel(m);
}

void WahLabProcessor::setModel(const wah::WahModel& m) {
    if (&m == activeModel) return;
    apvts.state.setProperty(kModelProperty, juce::String(m.id), nullptr);
    if (hostRate > 0.0) configure();
    else {
        setActiveModel(m);
        devTuning.refresh();
    }
    // Not a parameter, so tell the host the project changed.
    updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

void WahLabProcessor::devPartsSettled() {
    if (devTuning.parts() != builtParts && hostRate > 0.0) configure();  // also measures
    else devTuning.measure();
}

void WahLabProcessor::configure() {
    const int factorLog2 = oversamplingFactorLog2(hostRate, params::isOn(values.quality));
    auto os = std::make_unique<juce::dsp::Oversampling<float>>(
        (size_t)juce::jmax(1, numChannels), (size_t)factorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os->initProcessing((size_t)juce::jmax(1, maxBlock));
    const double circuitRate = hostRate * (1 << factorLog2);
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    const wah::WahModel* m = modelFromState();
    setActiveModel(*m);
    const wah::PartValues parts = devTuning.parts();
    const wah::WahConfig cfg{.source = params::toSource((int)values.source->load()), .parts = parts};
    std::array<wah::Wah, 2> fresh;
    const double q = values.q->load(), range = values.range->load(), knob = values.contour->load();
    for (auto& e : fresh) {
        e.prepare(*m, circuitRate, cfg);
        e.setControls(wah::pedalToPot(*m, response(), effectivePedal.load(std::memory_order_relaxed)), q, range, knob);
    }
    const int ch = juce::jmax(1, numChannels), block = juce::jmax(1, maxBlock);
    builtParts = parts;
    devTuning.refresh();

    {
        std::lock_guard<std::mutex> lock(configLock);
        engines = std::move(fresh);
        curveModel = devTuning.tuned();
        curveStale = true;
        secondEngineStale = false;
        oversampling = std::move(os);
        osFactorLog2 = factorLog2;
        pedalCoeff = 1.0 - std::exp(-1.0 / (kPedalSmoothingSeconds * circuitRate));
        autoCoeff = 1.0 - std::exp(-1.0 / (kAutoSmoothingSeconds * circuitRate));
        modelTrim = juce::Decibels::decibelsToGain(m->levelTrimDb);
        resetSmoothers(circuitRate, q, range, knob);
        dryDelay.prepare(ch, osLatency, block);
        autoWah.prepare(hostRate, block);
    }
    setLatencySamples(osLatency);
    // the readout, and the peak table that goes with the parts
    if (devTuning.tweaks().any() || devTuning.readout().valid) devTuning.measure();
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
    wetMix.reset(hostRate, kMixSeconds);
    wetMix.setCurrentAndTargetValue(params::isOn(values.wahOn) ? 1.0f : 0.0f);
    levelGain.reset(hostRate, 0.02);
}

void WahLabProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    std::optional<juce::AudioProcessLoadMeasurer::ScopedTimer> loadTimer;
    if (cpuMeterHolds.load(std::memory_order_relaxed) > 0) loadTimer.emplace(loadMeter, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || oversampling == nullptr) {
        buffer.clear();
        return;
    }

    const double pedalTarget = pedalSetup.readBlock(midi);
    if (pedalSetup.hasSomethingToSave()) triggerAsyncUpdate();  // into parameters, on the message thread
    updateTargets();

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    dryDelay.ensureCapacity(numSamples);  // the host sent more than promised
    autoWah.ensureCapacity(numSamples);

    meterInput(buffer, channels, numSamples);
    dryDelay.process(buffer, channels, numSamples);
    const bool autoOn = autoWah.process(autoSettings(), buffer.getArrayOfReadPointers(), channels, numSamples);
    runCircuit(buffer, channels, pedalTarget, autoOn);
    mixOutput(buffer, channels, numSamples);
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
    wetMix.setTargetValue(params::isOn(values.wahOn) ? 1.0f : 0.0f);
    // level out, and the boost footswitch on top: after the wah, on the wah and the dry signal
    const float boostDb = params::isOn(values.boost) ? values.boostDb->load() : 0.0f;
    levelGain.setTargetValue(juce::Decibels::decibelsToGain(values.output->load() + boostDb));
}

void WahLabProcessor::meterInput(const juce::AudioBuffer<float>& buffer, int channels, int numSamples) {
    float peakIn = 0.0f;
    for (int c = 0; c < channels; ++c) peakIn = juce::jmax(peakIn, buffer.getMagnitude(c, 0, numSamples));
    if (peakIn > inPeak.load(std::memory_order_relaxed)) inPeak.store(peakIn, std::memory_order_relaxed);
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

// The oversampled circuit, in place: one engine per channel, or one for both when they carry
// the same signal (a mono source on a stereo track).
void WahLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels, double pedalTarget, bool autoOn) {
    const int numSamples = buffer.getNumSamples();
    const bool same = channels == 2 && std::memcmp(buffer.getReadPointer(0), buffer.getReadPointer(1),
                                                   sizeof(float) * (size_t)numSamples) == 0;
    if (!same && secondEngineStale) {
        engines[1] = engines[0];  // same sizes: copies without allocating
        secondEngineStale = false;
    }
    const int active = same ? 1 : channels;

    juce::dsp::AudioBlock<float> block(buffer);
    auto sub = block.getSubsetChannelBlock(0, (size_t)channels);
    auto up = oversampling->processSamplesUp(sub);
    const int n = (int)up.getNumSamples();

    if (devTuning.takeTuned(curveModel)) curveStale = true;  // the Guts panel moved the travel
    const auto resp = response();
    if (curveStale || !curve.matches(curveModel, resp)) {  // on change only
        curve.build(curveModel, resp);
        curveStale = false;
    }
    for (int s = 0; s < n; ++s) {
        // the auto-wah takes the pedal over
        if (autoOn) smoothedPedal += autoCoeff * ((double)autoWah.pedal(s >> osFactorLog2) - smoothedPedal);
        else smoothedPedal += pedalCoeff * (pedalTarget - smoothedPedal);
        const double pedalNow = smoothedPedal;
        const double qv = qSmooth.getNextValue(), rv = rangeSmooth.getNextValue(), kv = knobSmooth.getNextValue();
        if (s % kPedalUpdateInterval == 0)
            for (int c = 0; c < active; ++c) engines[(size_t)c].setControls(curve(pedalNow), qv, rv, kv);
        const double gin = inScale.getNextValue(), gout = outScale.getNextValue();
        for (int c = 0; c < active; ++c) {
            double y = engines[(size_t)c].process(up.getSample(c, s) * gin) * gout;
            if (!std::isfinite(y)) y = 0.0;
            up.setSample(c, s, (float)juce::jlimit(-8.0, 8.0, y));
        }
    }
    if (same) {
        up.getSingleChannelBlock(1).copyFrom(up.getSingleChannelBlock(0));
        secondEngineStale = true;
    }
    oversampling->processSamplesDown(sub);
}

// Wah on/off crossfade with the dry signal, then level and boost.
void WahLabProcessor::mixOutput(juce::AudioBuffer<float>& buffer, int channels, int numSamples) {
    const auto& dry = dryDelay.output();
    float peakOut = 0.0f;
    for (int i = 0; i < numSamples; ++i) {
        const float mix = wetMix.getNextValue(), gain = levelGain.getNextValue();
        for (int c = 0; c < channels; ++c) {
            const float y = (buffer.getSample(c, i) * mix + dry.getSample(c, i) * (1.0f - mix)) * gain;
            buffer.setSample(c, i, y);
            peakOut = juce::jmax(peakOut, std::abs(y));
        }
    }
    if (peakOut > outPeak.load(std::memory_order_relaxed)) outPeak.store(peakOut, std::memory_order_relaxed);
}

double WahLabProcessor::displayPeakHz() const {
    const auto& m = tunedModel();
    return m.peakHzAt(wah::pedalToPot(m, response(), getEffectivePedal())) * rangeShift();
}

double WahLabProcessor::rangeShift() const {
    // Range moves the sweep by about that interval (wah::Wah::setVoicing), within the model's limit
    return std::pow(2.0, std::max((double)values.range->load(), model().rangeMin) / 12.0);
}

void WahLabProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}

void WahLabProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            needsConfigure.store(true);  // the model may have changed
            triggerAsyncUpdate();
        }
}

juce::AudioProcessorEditor* WahLabProcessor::createEditor() { return new WahLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WahLabProcessor(); }
