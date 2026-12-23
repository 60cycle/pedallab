// CPU load for a settings panel: the share of the real-time budget each block took, smoothed
// (JUCE's AudioProcessLoadMeasurer). Timed only while a panel holds it on, so a closed panel
// costs the audio thread nothing.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <optional>

class CpuMeter {
public:
    void prepare(double sampleRate, int maxBlock) { measurer.reset(sampleRate, maxBlock); }
    void hold(bool on) { holds.fetch_add(on ? 1 : -1, std::memory_order_relaxed); }  // message thread
    double load() const { return measurer.getLoadAsProportion(); }

    // On the audio thread: times one block, to the end of its scope, while a panel holds the meter.
    class Block {
    public:
        Block(CpuMeter& m, int samples) {
            if (m.holds.load(std::memory_order_relaxed) > 0) timer.emplace(m.measurer, samples);
        }

    private:
        std::optional<juce::AudioProcessLoadMeasurer::ScopedTimer> timer;
    };

private:
    juce::AudioProcessLoadMeasurer measurer;
    std::atomic<int> holds{0};
};
