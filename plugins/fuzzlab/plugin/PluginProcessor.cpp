#include "PluginProcessor.h"

#include <cmath>

#include "PluginEditor.h"

namespace {
constexpr int kControlUpdateInterval = 8;  // oversampled samples between pot updates
constexpr double kKnobSmoothingSeconds = 0.03;
constexpr double kDcBlockHz = 5.0;  // the output's DC blocker
}  // namespace

FuzzLabProcessor::FuzzLabProcessor()
    : LabProcessor("FuzzLab", params::createLayout()), values(apvts), devTuning(apvts.state) {
    devTuning.onPartsSettled = [this] {
        if (devTuning.parts() != builtParts && hostRate > 0.0) configure();
    };
    devTuning.tweaks.onStateChanged = [this] { stateChanged(); };
    apvts.addParameterListener(params::id::source, this);
    apvts.addParameterListener(params::id::quality, this);
}

FuzzLabProcessor::~FuzzLabProcessor() {
    cancelPendingUpdate();
    apvts.removeParameterListener(params::id::source, this);
    apvts.removeParameterListener(params::id::quality, this);
}

void FuzzLabProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    numChannels = juce::jmin(2, getTotalNumOutputChannels());
    cpu.prepare(sampleRate, samplesPerBlock);
    configure();
}

void FuzzLabProcessor::parameterChanged(const juce::String&, float) {
    needsConfigure.store(true);
    triggerAsyncUpdate();
}

void FuzzLabProcessor::stateRestored() {
    needsConfigure.store(true);  // the model may have changed
    triggerAsyncUpdate();
}

void FuzzLabProcessor::handleAsyncUpdate() {
    if (needsConfigure.exchange(false)) {
        if (hostRate > 0.0) configure();
        else setActive(modelFromState());
    }
}

void FuzzLabProcessor::setActive(const fuzz::FuzzModel& m) {
    activeModel = &m;
    devTuning.setModel(m);
}

const fuzz::FuzzModel& FuzzLabProcessor::modelFromState() const {
    if (const auto* m = fuzz::models::find(savedModelId().toStdString())) return *m;
    return *fuzz::models::all()[0];  // new instance, or a model this build doesn't have
}

void FuzzLabProcessor::setModel(const fuzz::FuzzModel& m) {
    if (&m == activeModel) return;
    saveModelId(m.id);
    if (hostRate > 0.0) configure();
    else setActive(m);
}

std::array<double, fuzz::kMaxKnobs> FuzzLabProcessor::knobTargets() const {
    std::array<double, fuzz::kMaxKnobs> k{};
    for (size_t i = 0; i < k.size(); ++i) k[i] = values.knobs[i]->load();
    return k;
}

float FuzzLabProcessor::outputGain() const { return juce::Decibels::decibelsToGain(values.output->load()); }

void FuzzLabProcessor::configure() {
    auto os = makeOversampling(hostRate, params::isOn(values.quality), numChannels, maxBlock);
    const double circuitRate = hostRate * (double)os->getOversamplingFactor();
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    const fuzz::FuzzModel& m = modelFromState();
    setActive(m);
    const auto knobs = knobTargets();
    const double guitar = values.guitarVolume->load();
    fuzz::PartValues parts = devTuning.parts();
    std::array<fuzz::Fuzz, 2> fresh;
    auto build = [&] {
        for (auto& e : fresh) {
            e.setPositions(fuzz::positionsFor(m, knobs, guitar));  // starts at these knobs' operating point
            e.prepare(m, circuitRate, {.source = params::toSource((int)values.source->load()), .parts = parts});
        }
    };
    try {
        build();
    } catch (const std::exception&) {  // Guts values with no DC operating point: the model's own
        parts = m.defaultParts();
        build();
    }
    {
        std::lock_guard<std::mutex> lock(configLock);
        circuit.set(std::move(fresh), std::move(os));
        modelTrim = juce::Decibels::decibelsToGain(m.levelTrimDb);
        dcPole = std::exp(-2.0 * juce::MathConstants<double>::pi * kDcBlockHz / hostRate);
        dcX = dcY = {};
        builtParts = parts;
        for (size_t i = 0; i < knobSmooth.size(); ++i) {
            knobSmooth[i].reset(circuitRate, kKnobSmoothingSeconds);
            knobSmooth[i].setCurrentAndTargetValue(knobs[i]);
        }
        guitarSmooth.reset(circuitRate, kKnobSmoothingSeconds);
        guitarSmooth.setCurrentAndTargetValue(guitar);
        inScale.reset(circuitRate, 0.02);
        inScale.setCurrentAndTargetValue(juce::Decibels::decibelsToGain((double)values.drive->load()));
        bypass.prepare(hostRate, numChannels, osLatency, maxBlock, params::isOn(values.fuzzOn), outputGain());
    }
    setLatencySamples(osLatency);
}

void FuzzLabProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Block timed(cpu, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || !circuit.ready()) {
        buffer.clear();
        return;
    }
    const auto knobs = knobTargets();
    for (size_t i = 0; i < knobSmooth.size(); ++i) knobSmooth[i].setTargetValue(knobs[i]);
    guitarSmooth.setTargetValue(values.guitarVolume->load());
    // Volts at digital full scale: how hard the guitar hits the pedal.
    inScale.setTargetValue(juce::Decibels::decibelsToGain((double)values.drive->load()));
    bypass.setTargets(params::isOn(values.fuzzOn), outputGain());

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    inPeak.raise(buffer, channels, numSamples);
    bypass.takeDry(buffer, channels, numSamples);
    runCircuit(buffer, channels);
    outPeak.raise(bypass.mix(buffer, channels, numSamples));
}

// The circuit, then the DC blocker. Its output in volts is the sample value: 1 V = full scale.
void FuzzLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int n = (int)up.getNumSamples();
    std::array<double, fuzz::kMaxKnobs> k{};
    for (int s = 0; s < n; ++s) {
        for (size_t i = 0; i < k.size(); ++i) k[i] = knobSmooth[i].getNextValue();
        const double g = guitarSmooth.getNextValue();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(k, g);  // no-op unless moved
        const double gin = inScale.getNextValue();
        for (int c = 0; c < active; ++c) {
            double y = circuit[c].process(up.getSample(c, s) * gin) * modelTrim;
            if (!std::isfinite(y)) y = 0.0;
            up.setSample(c, s, (float)juce::jlimit(-8.0, 8.0, y));
        }
    }
    circuit.down(buffer, channels);
    for (int c = 0; c < channels; ++c) {
        auto* d = buffer.getWritePointer(c);
        double x1 = dcX[(size_t)c], y1 = dcY[(size_t)c];
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const double x = d[i];
            y1 = x - x1 + dcPole * y1;
            x1 = x;
            d[i] = (float)y1;
        }
        dcX[(size_t)c] = x1;
        dcY[(size_t)c] = y1;
    }
}

juce::AudioProcessorEditor* FuzzLabProcessor::createEditor() { return new FuzzLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FuzzLabProcessor(); }
