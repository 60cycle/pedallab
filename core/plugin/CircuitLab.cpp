#include "CircuitLab.h"

#include <cstring>
#include <utility>

#include "DriveMatch.h"
#include "StereoCircuit.h"

CircuitLab::CircuitLab(const juce::Identifier& stateType, juce::AudioProcessorValueTreeState::ParameterLayout layout,
                       std::vector<ModelInfo> list, const char* onId, const char* pedalId)
    : LabProcessor(stateType, std::move(layout)),
      models(std::move(list)),
      footswitchId(onId),
      partTweaks(apvts.state),
      source(apvts.getRawParameterValue(params::id::source)),
      drive(apvts.getRawParameterValue(params::id::drive)),
      output(apvts.getRawParameterValue(params::id::output)),
      quality(apvts.getRawParameterValue(params::id::quality)),
      on(apvts.getRawParameterValue(onId)),
      pedalSetup(pedalId == nullptr ? nullptr
                                    : std::make_unique<PedalSetup>(
                                          apvts, std::strcmp(pedalId, params::id::pedal) == 0 ? nullptr : pedalId)) {
    const auto& first = models.front();
    partTweaks.setModel(first.id, first.name, first.parts);  // the lab's constructor starts the rest
    partTweaks.onSettled = [this] { partsSettled(); };
    partTweaks.onStateChanged = [this] { stateChanged(); };
    apvts.addParameterListener(params::id::source, this);
    apvts.addParameterListener(params::id::quality, this);
    // DRIVE matched; a project restored next keeps its own
    matchUntold = driveMatch::startMatched(apvts) && wrapperType == wrapperType_LV2;
}

CircuitLab::~CircuitLab() {
    cancelPendingUpdate();
    apvts.removeParameterListener(params::id::source, this);
    apvts.removeParameterListener(params::id::quality, this);
}

void CircuitLab::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    numChannels = juce::jmin(2, getTotalNumOutputChannels());
    cpu.prepare(sampleRate, samplesPerBlock);
    configure();
    if (std::exchange(matchUntold, false)) {
        auto* drivePrm = apvts.getParameter(params::id::drive);
        drivePrm->setValueNotifyingHost(drivePrm->getValue());
    }
}

void CircuitLab::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Block timed(cpu, buffer.getNumSamples());
    std::unique_lock<std::mutex> lock(configLock, std::try_to_lock);
    if (!lock.owns_lock() || !built) {
        buffer.clear();
        return;
    }
    double pedalNow = 0.0;
    if (pedalSetup != nullptr) {
        pedalNow = pedalSetup->readBlock(midi);
        if (pedalSetup->hasSomethingToSave()) triggerAsyncUpdate();  // into parameters, on the message thread
    }
    inScale.setTargetValue(driveGain());
    bypass.setTargets(params::isOn(on), outputGain());
    startBlock(pedalNow);

    const int channels = juce::jmin(numChannels, buffer.getNumChannels());
    inPreparedPieces(buffer, channels, maxBlock, [&](juce::AudioBuffer<float>& piece) {
        const int numSamples = piece.getNumSamples();
        const float in = PeakMeter::peakOf(piece, channels, numSamples);
        inPeak.raise(in);
        matchPeak.raise(in);
        bypass.takeDry(piece, channels, numSamples);
        runCircuit(piece, channels);
        outPeak.raise(bypass.mix(piece, channels, numSamples));
    });
}

juce::StringArray CircuitLab::modelNames() const {
    juce::StringArray names;
    for (const auto& m : models) names.add(juce::String::fromUTF8(m.name));
    return names;
}

void CircuitLab::setModel(int index) {
    if (index < 0 || index >= (int)models.size() || index == current) return;
    saveModelId(models[(size_t)index].id);
    if (hostRate > 0.0) configure();
    else setActive(index);
}

std::vector<LabProcessor::LabModel> CircuitLab::labModels() const {
    std::vector<LabModel> out;
    for (const auto& m : models) out.push_back({m.id, juce::String::fromUTF8(m.name)});
    return out;
}

void CircuitLab::selectModel(const juce::String& id) {
    for (size_t i = 0; i < models.size(); ++i)
        if (id == models[i].id) setModel((int)i);
}

juce::NamedValueSet CircuitLab::gutsValues(const juce::String& id, const juce::ValueTree& changed) const {
    for (const auto& m : models)
        if (id == m.id) return PartTweaks::valuesIn(m.parts, changed);
    return {};
}

juce::StringArray CircuitLab::setupParameterIds() const {
    auto ids = pedalSetup != nullptr ? params::pedalSetupIds() : juce::StringArray();
    ids.add(footswitchId);
    return ids;
}

float CircuitLab::outputGain() const { return juce::Decibels::decibelsToGain(output->load()); }

pedal::Source CircuitLab::sourceChoice() const { return params::toSource((int)source->load()); }

double CircuitLab::driveGain() const { return juce::Decibels::decibelsToGain((double)drive->load()); }

void CircuitLab::parameterChanged(const juce::String&, float) {
    needsConfigure.store(true);
    triggerAsyncUpdate();
}

void CircuitLab::stateRestored() {
    if (pedalSetup != nullptr) pedalSetup->stateRestored();
    needsConfigure.store(true);  // the model may have changed
    triggerAsyncUpdate();
}

void CircuitLab::handleAsyncUpdate() {
    if (pedalSetup != nullptr) pedalSetup->save();  // what the pedal input worked out on its own
    if (needsConfigure.exchange(false)) {
        if (hostRate > 0.0) configure();
        else setActive(indexFromState());  // restored before prepareToPlay: for the editor and its Guts panel
    }
}

int CircuitLab::indexFromState() const {
    const juce::String id = savedModelId();
    for (size_t i = 0; i < models.size(); ++i)
        if (id == models[i].id) return (int)i;
    return 0;
}

void CircuitLab::setActive(int index) {
    current = index;
    const auto& m = models[(size_t)index];
    partTweaks.setModel(m.id, m.name, m.parts);
    gutsChanged();
}

void CircuitLab::partsSettled() {
    if (partTweaks.values() != builtParts && hostRate > 0.0) configure();
    else gutsChanged();
}

void CircuitLab::configure() {
    auto os = makeOversampling(hostRate, params::isOn(quality), numChannels, maxBlock);
    const double circuitRate = hostRate * (double)os->getOversamplingFactor();
    const int osLatency = (int)std::lround(os->getLatencyInSamples());

    setActive(indexFromState());
    const auto& m = models[(size_t)current];
    std::vector<double> parts = partTweaks.values();
    try {
        buildCircuit(circuitRate, parts);
    } catch (const std::exception&) {  // Guts values with no DC operating point: the model's own
        parts.clear();
        for (const auto& spec : m.parts) parts.push_back(spec.value);
        buildCircuit(circuitRate, parts);
    }
    builtParts = parts;
    {
        std::lock_guard<std::mutex> lock(configLock);
        modelTrim = juce::Decibels::decibelsToGain(m.levelTrimDb);
        inScale.reset(circuitRate, 0.02);
        inScale.setCurrentAndTargetValue(driveGain());
        bypass.prepare(hostRate, numChannels, osLatency, maxBlock, params::isOn(on), outputGain());
        startCircuit(std::move(os), circuitRate);
        built = true;
    }
    setLatencySamples(osLatency);
}
