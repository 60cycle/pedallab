// The LFO's sweep as the display shows it: where it is within its swing, and its rate, from the
// time between its upward crossings of the swing's middle. Audio thread, but for the two values
// it publishes.
#pragma once

#include <atomic>

class SweepMeter {
public:
    void prepare(double sampleRate);
    void feed(double v);  // a sample of what the sweep follows (phase::Phaser::sweepSignal)
    void publish();       // once a block: position() and hz() for the editor

    float position() const { return shownPosition.load(); }  // 0..1, the bottom of the swing to its top
    float hz() const { return shownHz.load(); }               // 0 until a whole cycle has passed

private:
    double fs = 48000.0;
    long long n = 0, lastRise = -1;
    double cycleLo = 0.0, cycleHi = 0.0;  // since the last rise
    double swingLo = 0.0, swingHi = 0.0;  // the last whole cycle's (until there is one, all so far)
    bool haveCycle = false, above = false;
    double rate = 0.0, last = 0.0;
    std::atomic<float> shownPosition{0.5f}, shownHz{0.0f};
};
