// Turns the plugin's pedal inputs into one pedal position.
//
// Three inputs, the one that moved last wins:
// - Pedal parameter: the on-screen rocker and DAW automation. Used as is.
// - Expression parameter: for the host's MIDI learn (map your expression pedal to it).
// - MIDI controllers, for hosts that pass MIDI to plugins: CC 11 and CC 4 on any
//   channel; any other continuous controller that moves (4 value changes in a row),
//   bank select included, is adopted automatically, unless CC 11/4 was already seen.
//
// Expression and MIDI share the pedal calibration:
// - Auto range: heel..toe follows the lowest and highest values the pedal actually
//   sends, so pedals that only reach part of their range still sweep fully.
// - Learn: rock the pedal; the busiest controller (or the Expression parameter) and
//   its exact range are taken. Invert flips heel and toe.
//
// beginBlock/on*/target run on the audio thread; the atomics are for the UI and for
// persisting what was worked out (the processor writes it into parameters).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

struct PedalSettings {
    int channel = 0;        // 1..16, 0 = any
    int cc = -1;            // 0..127, -1 = automatic
    bool autoRange = true;  // range follows what the pedal sends
    float low = 0.0f, high = 1.0f;  // stored range: input values meaning heel and toe
    bool invert = false;
};

class PedalInput {
public:
    // ---- audio thread ----
    void beginBlock(const PedalSettings& s);
    void onPedalParameter(float value);
    void onExpressionParameter(float value);
    void onController(int channel, int cc, int value);  // channel 1..16
    double target() const;                               // pedal position, 0 = heel

    // ---- any thread ----
    void requestReset() { resetRequested.store(true); }
    void startLearn();
    std::atomic<bool> learning{false};

    // Set by the audio thread; the processor persists them into parameters.
    std::atomic<int> adoptRequest{-1};  // (channel - 1) * 128 + cc
    std::atomic<bool> rangeDirty{false};
    std::atomic<float> rangeLow{0.0f}, rangeHigh{1.0f};

    // For the UI.
    std::atomic<float> observedLow{-1.0f}, observedHigh{-1.0f};  // auto range, -1 = nothing yet
    std::atomic<int> adopted{-1};                                // auto-adopted controller
    std::atomic<int> followed{-1};  // what moved it last: a controller (channel - 1) * 128 + cc, -2 Expression
    std::atomic<bool> expressionSeen{false};                     // Expression parameter moved
    // Learn results: busiest MIDI controller and its range; Expression range as fallback.
    std::atomic<int> learnBest{-1};
    std::atomic<int> learnBestCount{0};
    std::atomic<int> learnBestLow{127}, learnBestHigh{0};
    std::atomic<int> learnBestValue{-1};  // its last value
    std::atomic<float> learnExprLow{1.0f}, learnExprHigh{0.0f};
    std::atomic<float> learnExprValue{0.0f};  // the Expression parameter's last value

private:
    enum class From { Pedal, Expression, Midi };
    PedalSettings settings;
    bool accepts(int channel, int cc) const;
    void observe(float value);

    double rawTarget = 0.5;
    From from = From::Pedal;
    bool sawStandardCc = false;
    int adoptedIdx = -1;
    int candidateIdx = -1, candidateCount = 0, candidateLast = -1;
    float obsLow = 2.0f, obsHigh = -1.0f;  // empty
    float storedLow = 0.0f, storedHigh = 1.0f;
    int assignmentKey = -1;
    std::atomic<bool> resetRequested{false};
    std::atomic<bool> learnReset{false};

    std::array<uint16_t, 16 * 128> changes{};
    std::array<int8_t, 16 * 128> last{}, lows{}, highs{};
};
