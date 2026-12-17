#include "PluginProcessor.h"

#include <cmath>

#include "PluginEditor.h"

namespace {
constexpr double kDcBlockHz = 5.0;  // the output's DC blocker
}  // namespace

FuzzLabProcessor::FuzzLabProcessor()
    : ModelLab("FuzzLab", params::createLayout(), fuzz::models::all(), params::knobIds, params::id::fuzzOn,
               params::id::guitarVolume),  // the volume pedal turns the guitar's volume
      guitarVolume(apvts.getRawParameterValue(params::id::guitarVolume)) {}

void FuzzLabProcessor::startEngine(fuzz::Fuzz& e, const fuzz::FuzzModel& m, const Rotations& knobs) {
    e.setPositions(fuzz::positionsFor(m, knobs, guitarVolume->load()));
}

void FuzzLabProcessor::startRun(double circuitRate) {
    guitarSmooth.reset(circuitRate, kKnobSmoothingSeconds);
    guitarSmooth.setCurrentAndTargetValue(guitarVolume->load());
    dcPole = std::exp(-2.0 * juce::MathConstants<double>::pi * kDcBlockHz / hostSampleRate());
    dcX = dcY = {};
}

// The circuit, then the DC blocker. Its output in volts is the sample value: 1 V = full scale.
void FuzzLabProcessor::runCircuit(juce::AudioBuffer<float>& buffer, int channels) {
    guitarSmooth.setTargetValue(guitarVolume->load());
    int active = 0;
    auto up = circuit.up(buffer, channels, active);
    const int n = (int)up.getNumSamples();
    for (int s = 0; s < n; ++s) {
        const Rotations k = nextKnobs();
        const double g = guitarSmooth.getNextValue();
        if (s % kControlUpdateInterval == 0)
            for (int c = 0; c < active; ++c) circuit[c].setControls(k, g);  // no-op unless moved
        const double gin = nextDrive();
        for (int c = 0; c < active; ++c) up.setSample(c, s, toSample(circuit[c].process(up.getSample(c, s) * gin)));
    }
    circuit.down(buffer, channels);
    for (int c = 0; c < channels; ++c) {
        auto* d = buffer.getWritePointer(c);
        double x1 = dcX[(size_t)c], y1 = dcY[(size_t)c];
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const double x = d[i];
            y1 = x - x1 + dcPole * y1;
            x1 = x;
            d[i] = (float)y1;
        }
        dcX[(size_t)c] = x1;
        dcY[(size_t)c] = y1;
    }
}

juce::AudioProcessorEditor* FuzzLabProcessor::createEditor() { return new FuzzLabEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FuzzLabProcessor(); }
