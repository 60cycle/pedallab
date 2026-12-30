#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "PluginEditor.h"

EchoLabProcessor::EchoLabProcessor()
    : ModelLab("EchoLab", params::createLayout(), echo::models::all(), params::knobIds, params::id::echoOn),
      mode(apvts.getRawParameterValue(params::id::mode)) {}

void EchoLabProcessor::startEngine(echo::Echo& e, const echo::EchoModel& m, const Rotations& knobs) {
    e.setPositions(echo::positionsFor(m, knobs));
    e.setMode(modeNow());
}

void EchoLabProcessor::startRun(double circuitRate) { meter.prepare(circuitRate); }

// The circuit. Its output in volts is the sample value: 1 V = full scale. Bypassed, it runs on: the
// repeats under way are there when it is switched back on.
void EchoLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int position = modeNow();
    for (int c = 0; c < 2; ++c) circuit[c].setMode(position);  // no-op unless the switch moved
    const int n = (int)up.getNumSamples();
    for (int s = 0; s < n; ++s) {
        const Rotations k = nextKnobs();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(k);  // no-op unless moved
        const double gin = nextDrive();
        double in = 0.0;
        for (int c = 0; c < active; ++c) {
            up.setSample(c, s, toSample(circuit[c].process(up.getSample(c, s) * gin)));
            in = std::max(in, std::abs(circuit[c].dryVolts()));
        }
        meter.feed(in);
    }
    const auto& first = circuit[0];
    meter.publish(first.delaySeconds(), first.centreDelaySeconds(), first.longestDelaySeconds(), first.fade());
    circuit.down(buffer, channels);
}

juce::AudioProcessorEditor* EchoLabProcessor::createEditor() { return new EchoLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EchoLabProcessor(); }
