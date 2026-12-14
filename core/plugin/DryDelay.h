// The dry signal for an effect's on/off crossfade, delayed by the oversampling's latency so it
// lines up with the effect.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

class DryDelay {
public:
    // Clears the delay line.
    void prepare(int channels, int latencySamples, int maxBlock) {
        ring.setSize(juce::jmax(1, channels), latencySamples + 1);
        ring.clear();
        write = 0;
        out.setSize(juce::jmax(1, channels), juce::jmax(1, maxBlock));
    }
    // For a host that sends more samples than it promised (allocates).
    void ensureCapacity(int numSamples) {
        if (numSamples > out.getNumSamples()) out.setSize(out.getNumChannels(), numSamples, false, false, true);
    }

    // Takes numSamples of the input; output() then holds them as they were `latency` samples ago.
    void process(const juce::AudioBuffer<float>& in, int channels, int numSamples) {
        const int size = ring.getNumSamples();
        for (int c = 0; c < channels; ++c) {
            const float* x = in.getReadPointer(c);
            float* r = ring.getWritePointer(c);
            float* d = out.getWritePointer(c);
            int w = write;
            for (int i = 0; i < numSamples; ++i) {
                r[w] = x[i];
                w = (w + 1) % size;
                d[i] = r[w];  // written `latency` samples ago
            }
        }
        write = (write + numSamples) % size;
    }
    const juce::AudioBuffer<float>& output() const { return out; }

private:
    juce::AudioBuffer<float> ring, out;
    int write = 0;
};
