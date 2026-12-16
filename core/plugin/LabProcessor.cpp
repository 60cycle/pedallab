#include "LabProcessor.h"

namespace {
const juce::Identifier kModelProperty{"model"};
}

LabProcessor::LabProcessor(const juce::Identifier& stateType,
                           juce::AudioProcessorValueTreeState::ParameterLayout layout)
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, stateType, std::move(layout)) {}

bool LabProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void LabProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}

void LabProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            stateRestored();
        }
}

juce::String LabProcessor::savedModelId() const { return apvts.state.getProperty(kModelProperty).toString(); }

void LabProcessor::saveModelId(const char* id) {
    apvts.state.setProperty(kModelProperty, juce::String(id), nullptr);
    stateChanged();
}

juce::String LabProcessor::modelId() const {
    const auto models = labModels();
    const auto id = savedModelId();
    for (const auto& m : models)
        if (m.id == id) return id;
    return models.empty() ? juce::String() : models.front().id;
}

Presets& LabProcessor::presets() {
    if (presetsOwned == nullptr) presetsOwned = std::make_unique<Presets>(*this);
    return *presetsOwned;
}

void LabProcessor::stateChanged() { updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); }
