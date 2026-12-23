#include "PluginProcessor.h"

#include <algorithm>

#include "PluginEditor.h"

CompLabProcessor::CompLabProcessor()
    : ModelLab("CompLab", params::createLayout(), comp::models::all(), params::knobIds, params::id::compOn) {}

void CompLabProcessor::startEngine(comp::Comp& e, const comp::CompModel& m, const Rotations& knobs) {
    e.setPositions(comp::positionsFor(m, knobs));
}

void CompLabProcessor::startRun(double) { reduction.store(0.0f, std::memory_order_relaxed); }

// The circuit. Its output in volts is the sample value: 1 V = full scale.
void CompLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int n = (int)up.getNumSamples();
    for (int s = 0; s < n; ++s) {
        const Rotations k = nextKnobs();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(k);  // no-op unless moved
        const double gin = nextDrive();
        for (int c = 0; c < active; ++c) up.setSample(c, s, toSample(circuit[c].process(up.getSample(c, s) * gin)));
    }
    double most = 0.0;
    for (int c = 0; c < active; ++c) most = std::max(most, circuit[c].reductionDb());
    reduction.store((float)most, std::memory_order_relaxed);
    circuit.down(buffer, channels);
}

juce::AudioProcessorEditor* CompLabProcessor::createEditor() { return new CompLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompLabProcessor(); }
