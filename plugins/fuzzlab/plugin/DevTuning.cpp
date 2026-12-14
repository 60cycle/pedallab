#include "DevTuning.h"

#include <cmath>

#include "PartText.h"
#include "models/Models.h"

namespace {
const juce::Identifier kDevTree{"dev"};
constexpr int kSettleMillis = 250;  // rebuild once the values stop changing this long

juce::Identifier partKey(int i) { return "part" + juce::String(i); }  // a part's property in its model's node
}  // namespace

bool DevTweaks::any() const {
    for (const double p : parts)
        if (!std::isnan(p)) return true;
    return false;
}

DevTuning::DevTuning(juce::ValueTree& s) : state(s), model_(fuzz::models::all()[0]) {}

void DevTuning::setModel(const fuzz::FuzzModel& m) {
    model_ = &m;
    measure();
}

DevTweaks DevTuning::tweaks() const {
    DevTweaks t;
    const auto node = state.getChildWithName(kDevTree).getChildWithName(model_->id);
    if (!node.isValid()) return t;
    for (int i = 0; i < model_->numParts(); ++i) {
        const auto v = node.getProperty(partKey(i));
        if (!v.isVoid()) t.parts[(size_t)i] = (double)v;
    }
    return t;
}

void DevTuning::setTweaks(const DevTweaks& t) {
    auto dev = state.getOrCreateChildWithName(kDevTree, nullptr);
    auto node = dev.getOrCreateChildWithName(model_->id, nullptr);
    node.removeAllProperties(nullptr);
    for (int i = 0; i < model_->numParts(); ++i)
        if (!std::isnan(t.parts[(size_t)i])) node.setProperty(partKey(i), t.parts[(size_t)i], nullptr);
    if (node.getNumProperties() == 0) dev.removeChild(node, nullptr);
    if (onStateChanged) onStateChanged();
    startTimer(kSettleMillis);
}

fuzz::PartValues DevTuning::parts() const {
    fuzz::PartValues v = model_->defaultParts();
    const DevTweaks t = tweaks();
    for (int i = 0; i < model_->numParts(); ++i) {
        const auto& spec = model_->parts[(size_t)i];
        if (!std::isnan(t.parts[(size_t)i])) v[(size_t)i] = juce::jlimit(spec.min, spec.max, t.parts[(size_t)i]);
    }
    return v;
}

void DevTuning::measure() {
    // A DC solve of the circuit alone (a line source): well under a millisecond.
    try {
        fuzz::Fuzz e;
        e.prepare(*model_, 48000.0, {.source = pedal::Source::Line, .parts = parts()});
        bias_ = e.bias();
        biasValid_ = true;
    } catch (const std::exception&) {
        bias_ = {};
        biasValid_ = false;
    }
}

void DevTuning::timerCallback() {
    stopTimer();
    measure();
    if (onPartsSettled) onPartsSettled();
}

juce::String DevTuning::summary() const {
    const auto p = parts();
    const auto t = tweaks();
    const auto& m = *model_;
    juce::String s;
    s << "FuzzLab Guts, " << juce::String::fromUTF8(m.name) << " (" << m.id << "):\n";
    for (int i = 0; i < m.numParts(); ++i) {
        const auto& spec = m.parts[(size_t)i];
        s << "  " << spec.name << " = " << ui::partText(p[(size_t)i]) << " " << spec.unit;
        if (!std::isnan(t.parts[(size_t)i])) s << "  (model: " << ui::partText(spec.value) << ")";
        s << "\n";
    }
    if (biasValid_) {
        s << "  bias:";
        for (const auto& b : bias_)
            if (b.name != nullptr) s << "  " << b.name << " " << juce::String(b.volts, 2) << " V";
        s << "\n";
    }
    return s;
}
