// The auto-wah: an envelope follower or an LFO that moves the pedal, one position per host
// sample, before the oversampling.
//   Envelope  at SENS s the pedal reaches the toe at -6 - 4.8 s dBFS and sits at the heel
//             kEnvSpanDb below that; ATTACK and RELEASE are the follower's times.
//   LFO       a raised cosine at RATE.
// DEPTH moves the pedal up from the heel, or down from the toe if negative.
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

class AutoWah {
public:
    enum class Mode { Off, Envelope, Lfo };  // the "auto" parameter's choices, in order
    struct Settings {
        Mode mode = Mode::Off;
        double depth = 1.0, sens = 5.0, attackMs = 10.0, releaseMs = 250.0, rateHz = 1.5;
    };

    // Keeps the envelope and the LFO's phase.
    void prepare(double hostRate, int maxBlock) {
        rate = hostRate;
        pedal_.assign((size_t)std::max(1, maxBlock), 0.0f);
    }
    // For a host that sends more samples than it promised (allocates).
    void ensureCapacity(int numSamples) {
        if ((int)pedal_.size() < numSamples) pedal_.resize((size_t)numSamples);
    }

    // Works out the pedal for numSamples samples of the input (the loudest channel drives the
    // envelope). False when off: the pedal is the player's, and the envelope starts from silence.
    bool process(const Settings& s, const float* const* in, int channels, int numSamples) {
        if (s.mode == Mode::Off) {
            envelope = 0.0;
            return false;
        }
        auto toPedal = [&s](double a) { return (float)(s.depth >= 0.0 ? s.depth * a : 1.0 + s.depth * a); };
        if (s.mode == Mode::Envelope) {
            const double ca = 1.0 - std::exp(-1000.0 / (s.attackMs * rate));
            const double cr = 1.0 - std::exp(-1000.0 / (s.releaseMs * rate));
            const double toeDb = -6.0 - 4.8 * s.sens, heelDb = toeDb - kEnvSpanDb;
            for (int i = 0; i < numSamples; ++i) {
                double x = 0.0;
                for (int c = 0; c < channels; ++c) x = std::max(x, (double)std::abs(in[c][i]));
                envelope += (x > envelope ? ca : cr) * (x - envelope);
                const double db = 20.0 * std::log10(envelope + 1e-9);
                pedal_[(size_t)i] = toPedal(std::clamp((db - heelDb) / kEnvSpanDb, 0.0, 1.0));
            }
        } else {
            const double inc = s.rateHz / rate;
            for (int i = 0; i < numSamples; ++i) {
                lfoPhase += inc;
                if (lfoPhase >= 1.0) lfoPhase -= 1.0;
                pedal_[(size_t)i] = toPedal(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * lfoPhase));
            }
        }
        return true;
    }

    // The pedal at host sample i of the last process() (0 = heel).
    float pedal(int i) const { return pedal_[(size_t)i]; }

private:
    static constexpr double kEnvSpanDb = 30.0;
    double rate = 48000.0;
    double envelope = 0.0, lfoPhase = 0.0;
    std::vector<float> pedal_;
};
