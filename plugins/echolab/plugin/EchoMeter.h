// What EchoLab's lamps and display show of the line: how loud each of the next repeats is now, from
// what went into the line one, two, ... eight delays ago (echo::Echo::dryVolts), faded as REPEATS
// fades it. Past the last lamp the light starts at the first again, for as long as the repeats go on.
// Audio thread, but for what the editor reads (atomics).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

class EchoMeter {
public:
    static constexpr int kRepeats = 8;

    // The engines' rate. Starts dark.
    void prepare(double sampleRate) {
        perSlot = std::max(1, (int)std::lround(sampleRate * kSlotSeconds));
        falls = std::exp(-1.0 / (sampleRate * kFallSeconds));
        inSlot = 0;
        envelope = slotPeak = 0.0;
        for (auto& h : history) h.store(0.0f, std::memory_order_relaxed);
    }
    // A sample of what goes into the line (V), the louder channel's.
    void feed(double volts) {
        envelope = std::max(std::abs(volts), falls * envelope);
        slotPeak = std::max(slotPeak, envelope);
        if (++inSlot < perSlot) return;
        const float again = (float)std::pow(fade.load(std::memory_order_relaxed), kRepeats) * into(kRepeats);
        const int next = (newest.load(std::memory_order_relaxed) + 1) % kSlots;
        history[(size_t)next].store(std::max((float)slotPeak, again), std::memory_order_relaxed);
        newest.store(next, std::memory_order_release);
        inSlot = 0;
        slotPeak = 0.0;
    }
    // Once a block: the line's delay as it is, as the TIME knob sets it, and the longest there is
    // (s); what each repeat is of the last (echo::Echo::fade).
    void publish(double delaySeconds, double centreSeconds, double longestSeconds, double eachRepeat) {
        delay.store((float)delaySeconds, std::memory_order_relaxed);
        centre.store((float)centreSeconds, std::memory_order_relaxed);
        longest.store((float)longestSeconds, std::memory_order_relaxed);
        fade.store((float)eachRepeat, std::memory_order_relaxed);
    }

    // The editor's. How loud repeat k (0 the first) is now: 1 for kFullVolts into the line.
    float repeat(int k) const {
        const float each = fade.load(std::memory_order_relaxed);
        return std::min(1.0f, into(k + 1) * std::pow(each, (float)k) / kFullVolts);
    }
    float centreSeconds() const { return centre.load(std::memory_order_relaxed); }
    // The delay as it is now, against the longest: 0..1.
    float position() const {
        return std::clamp(delay.load(std::memory_order_relaxed) / longest.load(std::memory_order_relaxed), 0.0f, 1.0f);
    }

private:
    static constexpr double kSlotSeconds = 0.005, kFallSeconds = 0.03;
    static constexpr int kSlots = 1536;  // 7.7 s: eight times the longest delay, 0.8 s with the Guts, and some
    static constexpr float kFullVolts = 0.3f;

    // What went into the line `delays` delays ago (V, peak).
    float into(int delays) const {
        const float ago = (float)delays * delay.load(std::memory_order_relaxed) / (float)kSlotSeconds;
        const int slots = std::clamp((int)std::lround(ago), 0, kSlots - 1);
        const int at = newest.load(std::memory_order_acquire) - slots;
        return history[(size_t)(at < 0 ? at + kSlots : at)].load(std::memory_order_relaxed);
    }

    std::array<std::atomic<float>, kSlots> history{};  // a ring, `newest` the last written
    std::atomic<int> newest{0};
    std::atomic<float> delay{0.2f}, centre{0.2f}, longest{0.3f}, fade{0.0f};
    int perSlot = 480, inSlot = 0;
    double falls = 0.0, envelope = 0.0, slotPeak = 0.0;
};
