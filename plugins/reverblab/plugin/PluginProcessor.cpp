#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "PluginEditor.h"

ReverbLabProcessor::ReverbLabProcessor()
    : ModelLab("ReverbLab", params::createLayout(), reverb::models::all(), params::knobIds, params::id::reverbOn),
      tank(apvts.getRawParameterValue(params::id::tank)),
      crash(apvts.getRawParameterValue(params::id::crash)) {}

void ReverbLabProcessor::startEngine(reverb::Reverb& e, const reverb::ReverbModel& m, const Rotations& knobs) {
    e.setPositions(reverb::positionsFor(m, knobs));
    e.setPan(pan());
}

void ReverbLabProcessor::startRun(double) {
    panDrive.store(-100.0f, std::memory_order_relaxed);
    crashed = params::isOn(crash);  // held down already: no kick
}

// The circuit. Its output in volts is the sample value: 1 V = full scale.
void ReverbLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int position = pan();
    for (int c = 0; c < active; ++c) circuit[c].setPan(position);  // no-op unless the knob moved
    if (const bool now = params::isOn(crash); now != crashed) {
        crashed = now;
        if (now)
            for (int c = 0; c < active; ++c) circuit[c].kick(1.0);
    }
    const int n = (int)up.getNumSamples();
    double most = 0.0;
    for (int s = 0; s < n; ++s) {
        const Rotations k = nextKnobs();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(k);  // no-op unless moved
        const double gin = nextDrive();
        for (int c = 0; c < active; ++c) {
            up.setSample(c, s, toSample(circuit[c].process(up.getSample(c, s) * gin)));
            most = std::max(most, std::abs(circuit[c].sendAmpereTurns()));
        }
    }
    const double rated = reverb::kRatedAmpereTurns * std::numbers::sqrt2;  // its peak
    panDrive.store((float)(20.0 * std::log10(std::max(most / rated, 1e-5))), std::memory_order_relaxed);
    circuit.down(buffer, channels);
}

juce::AudioProcessorEditor* ReverbLabProcessor::createEditor() { return new ReverbLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ReverbLabProcessor(); }
