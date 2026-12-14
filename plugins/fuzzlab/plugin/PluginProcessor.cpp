#include "PluginProcessor.h"

#include <cmath>
#include <cstring>

#include "PluginEditor.h"

namespace {
constexpr int kControlUpdateInterval = 8;  // oversampled samples between pot updates
constexpr double kKnobSmoothingSeconds = 0.03;
constexpr double kMixSeconds = 0.02;       // fuzz on/off crossfade
constexpr double kDcBlockHz = 5.0;          // the output's DC blocker

// Oversample until the circuit runs at >= 88.2 kHz (normal) or >= 176.4 kHz (high).
int oversamplingFactorLog2(double hostRate, bool high) {
    const double target = high ? 176000.0 : 88000.0;
    int factorLog2 = 0;
    while (hostRate * (1 << factorLog2) < target && factorLog2 < 3) ++factorLog2;
    return factorLog2;
}
}  // namespace

FuzzLabProcessor::FuzzLabProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "FuzzLab", params::createLayout()),
      values(apvts),
      devTuning(apvts.state) {
    devTuning.onPartsSettled = [this] {
        if (devTuning.parts() != builtParts && hostRate > 0.0) configure();
    };
    devTuning.onStateChanged = [this] { updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); };
    apvts.addParameterListener(params::id::source, this);
    apvts.addParameterListener(params::id::quality, this);
}

FuzzLabProcessor::~FuzzLabProcessor() {
    cancelPendingUpdate();
    apvts.removeParameterListener(params::id::source, this);
    apvts.removeParameterListener(params::id::quality, this);
}

bool FuzzLabProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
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

void FuzzLabProcessor::handleAsyncUpdate() {
    if (needsConfigure.exchange(false)) {
        if (hostRate > 0.0) configure();
        else setActive(*modelFromState());
    }
}

void FuzzLabProcessor::setActive(const fuzz::FuzzModel& m) {
    activeModel = &m;
    devTuning.setModel(m);
}

const fuzz::FuzzModel* FuzzLabProcessor::modelFromState() const {
    const auto id = apvts.state.getProperty(kModelProperty).toString();
    if (const auto* m = fuzz::models::find(id.toStdString())) return m;
    return fuzz::models::all()[0];  // new instance, or a model this build doesn't have
}

void FuzzLabProcessor::setModel(const fuzz::FuzzModel& m) {
    if (&m == activeModel) return;
    apvts.state.setProperty(kModelProperty, juce::String(m.id), nullptr);
    if (hostRate > 0.0) configure();
    else setActive(m);
    // Not a parameter, so tell the host the project changed.
    updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

std::array<double, fuzz::kMaxKnobs> FuzzLabProcessor::knobTargets() const {
    std::array<double, fuzz::kMaxKnobs> k{};
    for (size_t i = 0; i < k.size(); ++i) k[i] = values.knobs[i]->load();
    return k;
}

void FuzzLabProcessor::configure() {
    const int factorLog2 = oversamplingFactorLog2(hostRate, params::isOn(values.quality));
    auto os = std::make_unique<juce::dsp::Oversampling<float>>(
        (size_t)juce::jmax(1, numChannels), (size_t)factorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os->initProcessing((size_t)juce::jmax(1, maxBlock));
    const double circuitRate = hostRate * (1 << factorLog2);
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    const fuzz::FuzzModel* m = modelFromState();
    setActive(*m);
    const auto knobs = knobTargets();
    const double guitar = values.guitarVolume->load();
    fuzz::PartValues parts = devTuning.parts();
    std::array<fuzz::Fuzz, 2> fresh;
    auto build = [&] {
        for (auto& e : fresh) {
            e.setPositions(fuzz::positionsFor(*m, knobs, guitar));  // starts at these knobs' operating point
            e.prepare(*m, circuitRate, {.source = params::toSource((int)values.source->load()), .parts = parts});
        }
    };
    try {
        build();
    } catch (const std::exception&) {  // Guts values with no DC operating point: the model's own
        parts = m->defaultParts();
        build();
    }
    const int ch = juce::jmax(1, numChannels), block = juce::jmax(1, maxBlock);
    {
        std::lock_guard<std::mutex> lock(configLock);
        engines = std::move(fresh);
        secondEngineStale = false;
        oversampling = std::move(os);
        modelTrim = juce::Decibels::decibelsToGain(m->levelTrimDb);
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
        wetMix.reset(hostRate, kMixSeconds);
        wetMix.setCurrentAndTargetValue(params::isOn(values.fuzzOn) ? 1.0f : 0.0f);
        levelGain.reset(hostRate, 0.02);
        levelGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(values.output->load()));
        dryDelay.prepare(ch, osLatency, block);
    }
    setLatencySamples(osLatency);
}

void FuzzLabProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Block timed(cpu, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || oversampling == nullptr) {
        buffer.clear();
        return;
    }
    const auto knobs = knobTargets();
    for (size_t i = 0; i < knobSmooth.size(); ++i) knobSmooth[i].setTargetValue(knobs[i]);
    guitarSmooth.setTargetValue(values.guitarVolume->load());
    // Volts at digital full scale: how hard the guitar hits the pedal.
    inScale.setTargetValue(juce::Decibels::decibelsToGain((double)values.drive->load()));
    wetMix.setTargetValue(params::isOn(values.fuzzOn) ? 1.0f : 0.0f);
    levelGain.setTargetValue(juce::Decibels::decibelsToGain(values.output->load()));

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    dryDelay.ensureCapacity(numSamples);  // the host sent more than promised

    float peakIn = 0.0f;
    for (int c = 0; c < channels; ++c) peakIn = juce::jmax(peakIn, buffer.getMagnitude(c, 0, numSamples));
    if (peakIn > inPeak.load(std::memory_order_relaxed)) inPeak.store(peakIn, std::memory_order_relaxed);

    dryDelay.process(buffer, channels, numSamples);
    runCircuit(buffer, channels);
    mixOutput(buffer, channels, numSamples);
}

// The oversampled circuit, in place: one engine per channel, or one for both when they carry
// the same signal (a mono source on a stereo track). Its output in volts is the sample value:
// 1 V = full scale.
void FuzzLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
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
    std::array<double, fuzz::kMaxKnobs> k{};
    for (int s = 0; s < n; ++s) {
        for (size_t i = 0; i < k.size(); ++i) k[i] = knobSmooth[i].getNextValue();
        const double g = guitarSmooth.getNextValue();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) engines[(size_t)c].setControls(k, g);  // no-op unless moved
        const double gin = inScale.getNextValue();
        for (int c = 0; c < active; ++c) {
            double y = engines[(size_t)c].process(up.getSample(c, s) * gin) * modelTrim;
            if (!std::isfinite(y)) y = 0.0;
            up.setSample(c, s, (float)juce::jlimit(-8.0, 8.0, y));
        }
    }
    if (same) {
        up.getSingleChannelBlock(1).copyFrom(up.getSingleChannelBlock(0));
        secondEngineStale = true;
    }
    oversampling->processSamplesDown(sub);
    for (int c = 0; c < channels; ++c) {
        auto* d = buffer.getWritePointer(c);
        double x1 = dcX[(size_t)c], y1 = dcY[(size_t)c];
        for (int i = 0; i < numSamples; ++i) {
            const double x = d[i];
            y1 = x - x1 + dcPole * y1;
            x1 = x;
            d[i] = (float)y1;
        }
        dcX[(size_t)c] = x1;
        dcY[(size_t)c] = y1;
    }
}

// Fuzz on/off crossfade with the dry signal, then the output level.
void FuzzLabProcessor::mixOutput(juce::AudioBuffer<float>& buffer, int channels, int numSamples) {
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

void FuzzLabProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}

void FuzzLabProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            needsConfigure.store(true);  // the model may have changed
            triggerAsyncUpdate();
        }
}

juce::AudioProcessorEditor* FuzzLabProcessor::createEditor() { return new FuzzLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FuzzLabProcessor(); }
