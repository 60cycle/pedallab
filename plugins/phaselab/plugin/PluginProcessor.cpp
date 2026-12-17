#include "PluginProcessor.h"

#include "PluginEditor.h"

PhaseLabProcessor::PhaseLabProcessor()
    : ModelLab("PhaseLab", params::createLayout(), phase::models::all(), params::knobIds, params::id::phaseOn,
               params::id::speed),  // the expression pedal turns SPEED
      mode(apvts.getRawParameterValue(params::id::mode)) {}

void PhaseLabProcessor::startEngine(phase::Phaser& e, const phase::PhaseModel& m, const Rotations& knobs) {
    e.setPositions(phase::positionsFor(m, knobs));
    e.setMode(modeNow());
}

void PhaseLabProcessor::startRun(double circuitRate) { sweepMeter.prepare(circuitRate); }

// The circuit. Its output in volts is the sample value: 1 V = full scale. The bypassed pedal's
// LFO runs on, as the real one's does.
void PhaseLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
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
        for (int c = 0; c < active; ++c) up.setSample(c, s, toSample(circuit[c].process(up.getSample(c, s) * gin)));
        sweepMeter.feed(circuit[0].sweepSignal());
    }
    sweepMeter.publish();
    circuit.down(buffer, channels);
}

juce::AudioProcessorEditor* PhaseLabProcessor::createEditor() { return new PhaseLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaseLabProcessor(); }
