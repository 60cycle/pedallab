#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "PluginEditor.h"

namespace {
constexpr int kControlUpdateInterval = 8;  // oversampled samples between pot updates
constexpr double kKnobSmoothingSeconds = 0.03;
}  // namespace

// ---- SweepMeter

void SweepMeter::prepare(double sampleRate) {
    fs = sampleRate;
    n = 0;
    lastRise = -1;
    haveCycle = above = false;
    rate = 0.0;
    shownHz.store(0.0f);
}

void SweepMeter::feed(double v) {
    if (n == 0) cycleLo = cycleHi = swingLo = swingHi = v;
    ++n;
    last = v;
    cycleLo = std::min(cycleLo, v);
    cycleHi = std::max(cycleHi, v);
    if (!haveCycle) {
        swingLo = cycleLo;
        swingHi = cycleHi;
    }
    const double range = swingHi - swingLo;
    if (range < 1e-6) return;
    const double mid = 0.5 * (swingLo + swingHi), hysteresis = 0.1 * range;
    if (!above && v > mid + hysteresis) {
        above = true;
        if (lastRise >= 0) {
            rate = fs / (double)(n - lastRise);
            swingLo = cycleLo;
            swingHi = cycleHi;
            haveCycle = true;
        }
        lastRise = n;
        cycleLo = cycleHi = v;
    } else if (above && v < mid - hysteresis) {
        above = false;
    }
}

void SweepMeter::publish() {
    const double range = swingHi - swingLo;
    shownPosition.store(range > 1e-6 ? (float)std::clamp((last - swingLo) / range, 0.0, 1.0) : 0.5f);
    // A cycle that runs long (the knob turned down) shows the rate it is at most.
    double hz = rate;
    if (lastRise >= 0 && rate > 0.0) hz = std::min(rate, fs / (double)(n - lastRise));
    shownHz.store((float)hz);
}

// ---- PhaseLabProcessor

PhaseLabProcessor::PhaseLabProcessor()
    : LabProcessor("PhaseLab", params::createLayout()), values(apvts), partTweaks(apvts.state) {
    partTweaks.onSettled = [this] {
        measureBias();
        if (parts() != builtParts && hostRate > 0.0) configure();
    };
    partTweaks.onStateChanged = [this] { stateChanged(); };
    setActive(*activeModel);
    apvts.addParameterListener(params::id::source, this);
    apvts.addParameterListener(params::id::quality, this);
}

PhaseLabProcessor::~PhaseLabProcessor() {
    cancelPendingUpdate();
    apvts.removeParameterListener(params::id::source, this);
    apvts.removeParameterListener(params::id::quality, this);
}

void PhaseLabProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    numChannels = juce::jmin(2, getTotalNumOutputChannels());
    cpu.prepare(sampleRate, samplesPerBlock);
    configure();
}

void PhaseLabProcessor::parameterChanged(const juce::String&, float) {
    needsConfigure.store(true);
    triggerAsyncUpdate();
}

void PhaseLabProcessor::stateRestored() {
    needsConfigure.store(true);  // the model may have changed
    triggerAsyncUpdate();
}

void PhaseLabProcessor::handleAsyncUpdate() {
    if (needsConfigure.exchange(false)) {
        if (hostRate > 0.0) configure();
        else setActive(modelFromState());
    }
}

void PhaseLabProcessor::setActive(const phase::PhaseModel& m) {
    activeModel = &m;
    partTweaks.setModel(m.id, m.name, std::span(m.parts.data(), (size_t)m.numParts()));
    measureBias();
}

void PhaseLabProcessor::measureBias() {
    // The DC solves of the two circuits alone (a line source): well under a millisecond.
    try {
        phase::Phaser e;
        e.prepare(*activeModel, 48000.0, {.source = pedal::Source::Line, .parts = parts()});
        bias = e.bias();
        biasValid = true;
    } catch (const std::exception&) {
        bias = {};
        biasValid = false;
    }
}

juce::String PhaseLabProcessor::biasText() const {
    juce::String text = "Bias:";
    if (!biasValid) return text + "   no DC operating point with these values";
    for (const auto& b : bias)
        if (b.name != nullptr) text << "   " << b.name << " " << juce::String(b.volts, 2) << " V";
    return text;
}

const phase::PhaseModel& PhaseLabProcessor::modelFromState() const {
    if (const auto* m = phase::models::find(savedModelId().toStdString())) return *m;
    return *phase::models::all()[0];  // new instance, or a model this build doesn't have
}

void PhaseLabProcessor::setModel(const phase::PhaseModel& m) {
    if (&m == activeModel) return;
    saveModelId(m.id);
    if (hostRate > 0.0) configure();
    else setActive(m);
}

std::array<double, phase::kMaxKnobs> PhaseLabProcessor::knobTargets() const {
    std::array<double, phase::kMaxKnobs> k{};
    for (size_t i = 0; i < k.size(); ++i) k[i] = values.knobs[i]->load();
    return k;
}

float PhaseLabProcessor::outputGain() const { return juce::Decibels::decibelsToGain(values.output->load()); }

void PhaseLabProcessor::configure() {
    auto os = makeOversampling(hostRate, params::isOn(values.quality), numChannels, maxBlock);
    const double circuitRate = hostRate * (double)os->getOversamplingFactor();
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    const phase::PhaseModel& m = modelFromState();
    setActive(m);
    const auto knobs = knobTargets();
    const int mode = modeNow();
    phase::PartValues p = parts();
    std::array<phase::Phaser, 2> fresh;
    auto build = [&] {
        for (auto& e : fresh) {
            e.setPositions(phase::positionsFor(m, knobs));  // starts at these knobs' operating point
            e.setMode(mode);
            e.prepare(m, circuitRate, {.source = params::toSource((int)values.source->load()), .parts = p});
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
        builtMode = mode;
        for (size_t i = 0; i < knobSmooth.size(); ++i) {
            knobSmooth[i].reset(circuitRate, kKnobSmoothingSeconds);
            knobSmooth[i].setCurrentAndTargetValue(knobs[i]);
        }
        inScale.reset(circuitRate, 0.02);
        inScale.setCurrentAndTargetValue(juce::Decibels::decibelsToGain((double)values.drive->load()));
        bypass.prepare(hostRate, numChannels, osLatency, maxBlock, params::isOn(values.phaseOn), outputGain());
        sweepMeter.prepare(circuitRate);
    }
    setLatencySamples(osLatency);
}

void PhaseLabProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Block timed(cpu, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || !circuit.ready()) {
        buffer.clear();
        return;
    }
    const auto knobs = knobTargets();
    for (size_t i = 0; i < knobSmooth.size(); ++i) knobSmooth[i].setTargetValue(knobs[i]);
    // Volts at digital full scale: how hard the guitar hits the pedal.
    inScale.setTargetValue(juce::Decibels::decibelsToGain((double)values.drive->load()));
    bypass.setTargets(params::isOn(values.phaseOn), outputGain());

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    inPeak.raise(buffer, channels, numSamples);
    bypass.takeDry(buffer, channels, numSamples);
    runCircuit(buffer, channels);
    outPeak.raise(bypass.mix(buffer, channels, numSamples));
}

// The circuit. Its output in volts is the sample value: 1 V = full scale. The bypassed pedal's
// LFO runs on, as the real one's does.
void PhaseLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int mode = modeNow();
    if (mode != builtMode) {  // the switch: one matrix update
        builtMode = mode;
        for (int c = 0; c < 2; ++c) circuit[c].setMode(mode);
    }
    const int n = (int)up.getNumSamples();
    std::array<double, phase::kMaxKnobs> k{};
    for (int s = 0; s < n; ++s) {
        for (size_t i = 0; i < k.size(); ++i) k[i] = knobSmooth[i].getNextValue();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(k);  // no-op unless moved
        const double gin = inScale.getNextValue();
        for (int c = 0; c < active; ++c) {
            double y = circuit[c].process(up.getSample(c, s) * gin) * modelTrim;
            if (!std::isfinite(y)) y = 0.0;
            up.setSample(c, s, (float)juce::jlimit(-8.0, 8.0, y));
        }
        sweepMeter.feed(circuit[0].sweepSignal());
    }
    sweepMeter.publish();
    circuit.down(buffer, channels);
}

juce::AudioProcessorEditor* PhaseLabProcessor::createEditor() { return new PhaseLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaseLabProcessor(); }
