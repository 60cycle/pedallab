// A lab's circuit on the host's buffer, in place: oversampled, one engine per channel. While the
// two channels carry the same signal (a mono source on a stereo track) only the first engine runs
// and the second channel copies its output; when they part, the second engine starts as a copy
// of the first.
//
//   int active;
//   auto up = circuit.up(buffer, channels, active);
//   for each oversampled sample s, for c < active: up.setSample(c, s, circuit[c].process(...));
//   circuit.down(buffer, channels);
#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cstring>
#include <memory>

// The oversampling for a host rate: the circuit runs at >= 88.2 kHz (Quality normal) or
// >= 176.4 kHz (high).
inline std::unique_ptr<juce::dsp::Oversampling<float>> makeOversampling(double hostRate, bool high, int channels,
                                                                       int maxBlock) {
    const double target = high ? 176000.0 : 88000.0;
    int factorLog2 = 0;
    while (hostRate * (1 << factorLog2) < target && factorLog2 < 3) ++factorLog2;
    auto os = std::make_unique<juce::dsp::Oversampling<float>>(
        (size_t)juce::jmax(1, channels), (size_t)factorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
        true, true);
    os->initProcessing((size_t)juce::jmax(1, maxBlock));
    return os;
}

// The host's block in pieces the oversampling was prepared for, at most `maxBlock` samples (what
// prepareToPlay promised), each through `process`. An LV2 host may send more; JUCE's VST3 and AU
// wrappers refuse it. A block within the promise is one piece: the buffer itself.
template <typename Process>
void inPreparedPieces(juce::AudioBuffer<float>& buffer, int channels, int maxBlock, Process&& process) {
    const int numSamples = buffer.getNumSamples(), most = juce::jmax(1, maxBlock);
    if (numSamples <= most) {
        process(buffer);
        return;
    }
    for (int start = 0; start < numSamples; start += most) {
        // refers to the buffer's samples: no allocation
        juce::AudioBuffer<float> piece(buffer.getArrayOfWritePointers(), channels, start,
                                       juce::jmin(most, numSamples - start));
        process(piece);
    }
}

template <typename Engine>
class StereoCircuit {
public:
    // Engines built for the oversampling's rate, swapped in (under the processor's lock).
    void set(std::array<Engine, 2>&& fresh, std::unique_ptr<juce::dsp::Oversampling<float>> os) {
        engines = std::move(fresh);
        oversampling = std::move(os);
        secondStale = false;
    }
    bool ready() const { return oversampling != nullptr; }
    Engine& operator[](int channel) { return engines[(size_t)channel]; }

    // The buffer's first `channels` channels, upsampled; `active`: how many engines to run on
    // them (1 while the two are the same).
    juce::dsp::AudioBlock<float> up(juce::AudioBuffer<float>& buffer, int channels, int& active) {
        const int numSamples = buffer.getNumSamples();
        same = channels == 2 && std::memcmp(buffer.getReadPointer(0), buffer.getReadPointer(1),
                                            sizeof(float) * (size_t)numSamples) == 0;
        if (!same && secondStale) {
            engines[1] = engines[0];  // same sizes: copies without allocating
            secondStale = false;
        }
        active = same ? 1 : channels;
        upsampled = oversampling->processSamplesUp(subset(buffer, channels));
        return upsampled;
    }

    // The engines' output back into the buffer.
    void down(juce::AudioBuffer<float>& buffer, int channels) {
        if (same) {
            upsampled.getSingleChannelBlock(1).copyFrom(upsampled.getSingleChannelBlock(0));
            secondStale = true;
        }
        auto block = subset(buffer, channels);
        oversampling->processSamplesDown(block);
    }

private:
    static juce::dsp::AudioBlock<float> subset(juce::AudioBuffer<float>& buffer, int channels) {
        return juce::dsp::AudioBlock<float>(buffer).getSubsetChannelBlock(0, (size_t)channels);
    }

    std::array<Engine, 2> engines;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::dsp::AudioBlock<float> upsampled;  // this block's, between up() and down()
    bool same = false;
    bool secondStale = false;  // the second engine skipped while the channels were the same
};
