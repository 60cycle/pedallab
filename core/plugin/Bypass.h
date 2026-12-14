// An effect's on/off footswitch: a short crossfade between the effect and the dry signal, the dry
// one delayed by the oversampling's latency so the two line up. Then the output level, on both.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

class Bypass {
public:
    // Off the audio thread. Clears the delay line; the switch and the level start at `on` and
    // `gain`, with no fade.
    void prepare(double hostRate, int channels, int latencySamples, int maxBlock, bool on, float gain) {
        ring.setSize(juce::jmax(1, channels), latencySamples + 1);
        ring.clear();
        write = 0;
        dry.setSize(juce::jmax(1, channels), juce::jmax(1, maxBlock));
        wet.reset(hostRate, kFadeSeconds);
        wet.setCurrentAndTargetValue(on ? 1.0f : 0.0f);
        level.reset(hostRate, kFadeSeconds);
        level.setCurrentAndTargetValue(gain);
    }

    // Audio thread, from here on.

    // Where the switch and the level are now: they fade there.
    void setTargets(bool on, float gain) {
        wet.setTargetValue(on ? 1.0f : 0.0f);
        level.setTargetValue(gain);
    }

    // The block's input, before the effect writes over it: kept, delayed, as the dry signal.
    // Allocates if the host sends more samples than it promised.
    void takeDry(const juce::AudioBuffer<float>& in, int channels, int numSamples) {
        if (numSamples > dry.getNumSamples()) dry.setSize(dry.getNumChannels(), numSamples, false, false, true);
        const int size = ring.getNumSamples();
        for (int c = 0; c < channels; ++c) {
            const float* x = in.getReadPointer(c);
            float* r = ring.getWritePointer(c);
            float* d = dry.getWritePointer(c);
            int w = write;
            for (int i = 0; i < numSamples; ++i) {
                r[w] = x[i];
                w = (w + 1) % size;
                d[i] = r[w];  // written `latency` samples ago
            }
        }
        write = (write + numSamples) % size;
    }

    // The effect's output in `buffer` crossfaded with the dry signal, times the level. Returns
    // the output's peak.
    float mix(juce::AudioBuffer<float>& buffer, int channels, int numSamples) {
        float peak = 0.0f;
        for (int i = 0; i < numSamples; ++i) {
            const float m = wet.getNextValue(), gain = level.getNextValue();
            for (int c = 0; c < channels; ++c) {
                const float y = (buffer.getSample(c, i) * m + dry.getSample(c, i) * (1.0f - m)) * gain;
                buffer.setSample(c, i, y);
                peak = juce::jmax(peak, std::abs(y));
            }
        }
        return peak;
    }

private:
    static constexpr double kFadeSeconds = 0.02;  // the switch's crossfade, and a level change
    juce::AudioBuffer<float> ring, dry;
    int write = 0;
    juce::SmoothedValue<float> wet, level;
};
