#include "DevTuning.h"

#include "models/Models.h"

DevTuning::DevTuning(juce::ValueTree& state) : tweaks(state), model_(fuzz::models::all()[0]) {
    tweaks.onSettled = [this] {
        measure();
        if (onPartsSettled) onPartsSettled();
    };
}

void DevTuning::setModel(const fuzz::FuzzModel& m) {
    model_ = &m;
    tweaks.setModel(m.id, m.name, std::span(m.parts.data(), (size_t)m.numParts()));
    measure();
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

juce::String DevTuning::biasText() const {
    juce::String text = "Bias:";
    if (!biasValid_) return text + "   no DC operating point with these values";
    for (const auto& b : bias_)
        if (b.name != nullptr) text << "   " << b.name << " " << juce::String(b.volts, 2) << " V";
    return text;
}
