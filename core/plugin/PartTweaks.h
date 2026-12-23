// The Guts panel's part values, for labs whose models offer them (pedal::PartSpec): what the
// panel changed for the current model, kept in the plugin state per model id (a "guts" child, a
// node per model, a property per changed part, named by its key). A saved project and a preset
// hold every value of their models, the models' own too (LabProcessor, Presets). The lab
// rebuilds its circuit once the values stop changing for a moment (onSettled).
#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

#include <array>
#include <cmath>
#include <functional>
#include <span>
#include <vector>

#include "PartText.h"
#include "Parts.h"

class PartTweaks : private juce::Timer {
public:
    explicit PartTweaks(juce::ValueTree& s) : state(s) {}
    ~PartTweaks() override { stopTimer(); }

    std::function<void()> onSettled;       // the values stopped changing: rebuild the circuit
    std::function<void()> onStateChanged;  // the values in the plugin state changed

    // All on the message thread.

    // The model the values are for: its id (saved), its name (shown) and its parts, in order.
    void setModel(const char* id, const char* name, std::span<const pedal::PartSpec> parts);
    const char* modelId() const { return id; }
    const char* modelName() const { return name; }
    int numParts() const { return (int)specs.size(); }
    const pedal::PartSpec& spec(int part) const { return specs[(size_t)part]; }

    bool changed(int part) const { return !std::isnan(tweak(part)); }
    double value(int part) const;           // in effect: the changed value, or the model's
    void setValue(int part, double value);  // NaN: back to the model's; applies once settled
    void resetAll();  // every part back to the model's (what else the lab keeps in its node stays)

    // The values in effect, in the model's part order.
    std::vector<double> values() const;
    // The same, as an array of a model's part values (the model's own past numParts()).
    template <size_t N>
    std::array<double, N> values() const {
        std::array<double, N> v{};
        for (int i = 0; i < (int)N && i < numParts(); ++i) v[(size_t)i] = value(i);
        return v;
    }

    // The values as text to paste back into the model: `heading`, then a line per part.
    juce::String summary(const juce::String& heading) const;

    // The values in effect for a model's `parts` with `changed` (its node; invalid: none
    // changed): every part's, by its key.
    static juce::NamedValueSet valuesIn(std::span<const pedal::PartSpec> parts, const juce::ValueTree& changed);
    static double savedIn(const juce::ValueTree& node, const pedal::PartSpec& spec);  // by its key; NaN if none

private:
    void timerCallback() override;
    double tweak(int part) const;  // NaN if not changed
    static double valueIn(const pedal::PartSpec& spec, double tweak);  // in effect
    juce::ValueTree modelNode() const;
    void changedState();

    juce::ValueTree& state;
    const char* id = "";
    const char* name = "";
    std::span<const pedal::PartSpec> specs;
};
