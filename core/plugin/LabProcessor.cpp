#include "LabProcessor.h"

#include <algorithm>
#include <cmath>

namespace {
const juce::Identifier kModelProperty{"model"};
constexpr double kSameGuts = 1e-5;  // two Guts values closer than this, relatively, are the same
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
    auto state = apvts.copyState();
    // Every Guts value of the model playing and of those with values changed (a model this build
    // hasn't keeps what it holds).
    auto gutsTree = state.getOrCreateChildWithName(kGuts, nullptr);
    juce::StringArray ids;
    for (const auto& node : gutsTree) ids.addIfNotAlreadyThere(node.getType().toString());
    const auto models = labModels();
    const auto playing = state[kModelProperty].toString();
    if (std::any_of(models.begin(), models.end(), [&](const LabModel& m) { return m.id == playing; }))
        ids.addIfNotAlreadyThere(playing);
    else if (!models.empty())
        ids.addIfNotAlreadyThere(models.front().id);  // none saved yet, or one this build hasn't
    for (const auto& id : ids) {
        const auto values = gutsValues(id, gutsTree.getChildWithName(id));
        if (values.isEmpty()) continue;
        juce::ValueTree node(id);
        for (const auto& v : values) node.setProperty(v.name, v.value, nullptr);
        gutsTree.removeChild(gutsTree.getChildWithName(id), nullptr);
        gutsTree.appendChild(node, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void LabProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) {
            auto state = juce::ValueTree::fromXml(*xml);
            // The Guts values as the state keeps them: those that differ from the model's own.
            auto gutsTree = state.getChildWithName(kGuts);
            for (int i = gutsTree.getNumChildren(); --i >= 0;) {
                const auto id = gutsTree.getChild(i).getType().toString();
                const auto values = gutsValues(id, gutsTree.getChild(i));
                if (values.isEmpty()) continue;  // a model this build hasn't: kept as it is
                gutsTree.removeChild(i, nullptr);
                if (const auto changed = changedGuts(id, values); changed.getNumProperties() > 0)
                    gutsTree.addChild(changed, i, nullptr);
            }
            apvts.replaceState(state);
            stateRestored();
        }
}

juce::ValueTree LabProcessor::changedGuts(const juce::String& modelId, const juce::NamedValueSet& values) const {
    juce::ValueTree node(modelId);
    for (const auto& v : values) node.setProperty(v.name, v.value, nullptr);
    for (const auto& v : values) {
        node.removeProperty(v.name, nullptr);
        if (!sameGuts(gutsValues(modelId, node), values)) node.setProperty(v.name, v.value, nullptr);
    }
    return node;
}

bool LabProcessor::sameGuts(const juce::NamedValueSet& a, const juce::NamedValueSet& b) {
    if (a.size() != b.size()) return false;
    for (const auto& v : a) {
        const auto* other = b.getVarPointer(v.name);
        if (other == nullptr) return false;
        const double x = v.value, y = *other;
        if (std::abs(x - y) > kSameGuts * juce::jmax(std::abs(x), std::abs(y))) return false;
    }
    return true;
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

juce::String LabProcessor::modelName(const juce::String& id) const {
    for (const auto& m : labModels())
        if (m.id == id) return m.name;
    return {};
}

void LabProcessor::playModel(const juce::String& model, const juce::NamedValueSet& guts) {
    if (modelName(model).isEmpty()) return;
    // The model's node in the state's Guts child: the circuit is rebuilt with it, by the model's
    // change or else here.
    bool gutsChanged = false;
    auto gutsTree = apvts.state.getChildWithName(kGuts);
    if (const auto now = gutsTree.getChildWithName(model); !sameGuts(gutsValues(model, now), guts)) {
        if (!gutsTree.isValid()) {
            gutsTree = juce::ValueTree(kGuts);
            apvts.state.appendChild(gutsTree, nullptr);
        }
        gutsTree.removeChild(now, nullptr);
        if (const auto changed = changedGuts(model, guts); changed.getNumProperties() > 0)
            gutsTree.appendChild(changed, nullptr);
        gutsChanged = true;
    }
    if (model != modelId()) selectModel(model);
    else if (gutsChanged) stateRestored();
}

Presets& LabProcessor::presets() {
    if (presetsOwned == nullptr) presetsOwned = std::make_unique<Presets>(*this);
    return *presetsOwned;
}

void LabProcessor::stateChanged() { updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); }
