// A level meter's peak for an editor's display: the audio thread raises it, the editor takes it
// each frame, which starts it again from zero.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

class PeakMeter {
public:
    // Audio thread: a peak (linear, 1 = full scale), or the peak of a buffer's channels.
    void raise(float peak) {
        if (peak > value.load(std::memory_order_relaxed)) value.store(peak, std::memory_order_relaxed);
    }
    void raise(const juce::AudioBuffer<float>& buffer, int channels, int numSamples) {
        raise(peakOf(buffer, channels, numSamples));
    }
    static float peakOf(const juce::AudioBuffer<float>& buffer, int channels, int numSamples) {
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c) peak = juce::jmax(peak, buffer.getMagnitude(c, 0, numSamples));
        return peak;
    }

    // Message thread: the peak since the last call.
    float take() { return value.exchange(0.0f, std::memory_order_relaxed); }

private:
    std::atomic<float> value{0.0f};
};
