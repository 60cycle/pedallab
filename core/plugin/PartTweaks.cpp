#include "PartTweaks.h"

namespace {
const juce::Identifier kDevTree{"dev"};
constexpr int kSettleMillis = 250;  // rebuild once the values stop changing this long
}  // namespace

double PartTweaks::savedIn(const juce::ValueTree& node, const pedal::PartSpec& spec) {
    const auto v = node.getProperty(spec.key);
    return v.isVoid() ? NAN : (double)v;
}

void PartTweaks::setModel(const char* modelId, const char* modelName, std::span<const pedal::PartSpec> parts) {
    id = modelId;
    name = modelName;
    specs = parts;
}

juce::ValueTree PartTweaks::modelNode() const { return state.getChildWithName(kDevTree).getChildWithName(id); }

double PartTweaks::tweak(int part) const { return savedIn(modelNode(), spec(part)); }

double PartTweaks::valueIn(const pedal::PartSpec& s, double tweak) {
    return std::isnan(tweak) ? s.value : juce::jlimit(s.min, s.max, tweak);
}

double PartTweaks::value(int part) const { return valueIn(spec(part), tweak(part)); }

std::vector<double> PartTweaks::values() const {
    std::vector<double> v;
    for (int i = 0; i < numParts(); ++i) v.push_back(value(i));
    return v;
}

juce::NamedValueSet PartTweaks::valuesIn(std::span<const pedal::PartSpec> parts, const juce::ValueTree& changed) {
    juce::NamedValueSet out;
    for (int i = 0; i < (int)parts.size(); ++i)
        out.set(parts[(size_t)i].key, valueIn(parts[(size_t)i], savedIn(changed, parts[(size_t)i])));
    return out;
}

void PartTweaks::setValue(int part, double v) {
    auto dev = state.getOrCreateChildWithName(kDevTree, nullptr);
    auto node = dev.getOrCreateChildWithName(id, nullptr);
    if (std::isnan(v)) node.removeProperty(spec(part).key, nullptr);
    else node.setProperty(spec(part).key, v, nullptr);
    if (node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    changedState();
}

void PartTweaks::resetAll() {
    auto dev = state.getChildWithName(kDevTree);
    auto node = dev.getChildWithName(id);
    for (const auto& s : specs) node.removeProperty(s.key, nullptr);
    if (node.isValid() && node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    changedState();
}

void PartTweaks::changedState() {
    if (onStateChanged) onStateChanged();
    startTimer(kSettleMillis);
}

void PartTweaks::timerCallback() {
    stopTimer();
    if (onSettled) onSettled();
}

juce::String PartTweaks::summary(const juce::String& heading) const {
    juce::String s;
    s << heading << ", " << juce::String::fromUTF8(name) << ":\n";
    for (int i = 0; i < numParts(); ++i) {
        const auto& p = spec(i);
        s << "  " << p.name << " = " << ui::partText(value(i)) << " " << p.unit;
        if (changed(i)) s << "  (model: " << ui::partText(p.value) << ")";
        s << "\n";
    }
    return s;
}
