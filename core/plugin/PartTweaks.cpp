#include "PartTweaks.h"

namespace {
const juce::Identifier kDevTree{"dev"};
constexpr int kSettleMillis = 250;  // rebuild once the values stop changing this long

juce::Identifier partKey(int i) { return "part" + juce::String(i); }  // a part's property in its model's node
}  // namespace

void PartTweaks::setModel(const char* modelId, const char* modelName, std::span<const pedal::PartSpec> parts) {
    id = modelId;
    name = modelName;
    specs = parts;
}

juce::ValueTree PartTweaks::modelNode() const { return state.getChildWithName(kDevTree).getChildWithName(id); }

double PartTweaks::tweak(int part) const {
    const auto v = modelNode().getProperty(partKey(part));
    return v.isVoid() ? NAN : (double)v;
}

double PartTweaks::valueIn(const pedal::PartSpec& s, double tweak) {
    return std::isnan(tweak) ? s.value : juce::jlimit(s.min, s.max, tweak);
}

double PartTweaks::value(int part) const { return valueIn(spec(part), tweak(part)); }

juce::NamedValueSet PartTweaks::valuesIn(std::span<const pedal::PartSpec> parts, const juce::ValueTree& changed) {
    juce::NamedValueSet out;
    for (int i = 0; i < (int)parts.size(); ++i) {
        const auto v = changed.getProperty(partKey(i));
        out.set(partKey(i), valueIn(parts[(size_t)i], v.isVoid() ? NAN : (double)v));
    }
    return out;
}

void PartTweaks::setValue(int part, double v) {
    auto dev = state.getOrCreateChildWithName(kDevTree, nullptr);
    auto node = dev.getOrCreateChildWithName(id, nullptr);
    if (std::isnan(v)) node.removeProperty(partKey(part), nullptr);
    else node.setProperty(partKey(part), v, nullptr);
    if (node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    changedState();
}

void PartTweaks::resetAll() {
    auto dev = state.getChildWithName(kDevTree);
    if (dev.isValid()) dev.removeChild(dev.getChildWithName(id), nullptr);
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
    s << heading << ", " << juce::String::fromUTF8(name) << " (" << id << "):\n";
    for (int i = 0; i < numParts(); ++i) {
        const auto& p = spec(i);
        s << "  " << p.name << " = " << ui::partText(value(i)) << " " << p.unit;
        if (changed(i)) s << "  (model: " << ui::partText(p.value) << ")";
        s << "\n";
    }
    return s;
}
