// The NE570 and NE571 compander, the chip that keeps a bucket-brigade line's noise down: half of
// it squeezes the signal to half its range in dB ahead of the line, the other half stretches it
// back behind it. In a DKCircuit netlist, from its data sheet (onsemi NE570/D, and AN174).
//
// Each half has a full-wave rectifier (pin 2 or 15, 10k into 1.8 V), whose current charges the
// capacitor on pin 1 or 16; a gain cell (pin 3 or 14, 20k into 1.8 V) that passes its input
// current on, times the averaged current over 140 uA; and an op-amp at 1.8 V, 20k (pin 6 or 11)
// and 30k to ground at its summing node, where the cell's current goes. With the cell in the
// op-amp's feedback it halves decibels, with the cell in front of it it doubles them.
//
// The gain is a sample old: the capacitor moves it over milliseconds. Left out: the cell's
// distortion (0.3 % typical, trimmed or not) and its limit at 140 uA, 2.8 V into its 20k.
#pragma once

#include <cmath>

#include "DKCircuit.h"

namespace pedal {

inline constexpr double kCompanderRef = 1.8;  // the inputs' and the op-amps' voltage (V)

// One half's nodes. The op-amp is the pedal's to add (addOpAmp, its + input at `ref`), as are the
// parts round it.
struct CompanderPins {
    int ref = -1;        // a node held at kCompanderRef above `low`
    int low = DKCircuit::ground;  // pin 4, its lower supply
    int rectifier = -1;  // pin 2 or 15
    int cell = -1;       // pin 3 or 14
    int resistor = -1;   // pin 6 or 11
    int summing = -1;    // pin 5 or 12, the op-amp's - input
};

// The rectifier's average: the current that sets the cell's gain, which the engine steps.
class Compander {
public:
    // Adds the half to the netlist. The circuit's owner reads the voltage across the rectifier's
    // resistor (an output of the netlist, from pin `rectifier` to `ref`) and gives it to step().
    // farads: the capacitor on pin 1 or 16.
    void add(DKCircuit& dk, const CompanderPins& pins, double farads) {
        dk.addResistor(pins.rectifier, pins.ref, kRectifierOhms);
        dk.addResistor(pins.cell, pins.ref, kCellOhms);
        dk.addResistor(pins.resistor, pins.summing, 20e3);
        dk.addResistor(pins.summing, pins.low, 30e3);
        // a multiplier: an OTA so far from its bend that it is a straight line
        ota = dk.addOta(pins.cell, pins.ref, pins.summing, -1, {.gain = 2.0 * kFar / (kCellOhms * kUnity), .Vt = kFar});
        seconds = kRectifierOhms * farads;
    }
    void prepare(DKCircuit& dk, double sampleRate) {
        share = 1.0 - std::exp(-1.0 / (sampleRate * seconds));
        before = 0.0;
        average = kIdle;
        dk.setOtaBias(ota, average);
    }
    void step(DKCircuit& dk, double rectifierVolts) {
        const double now = std::abs(rectifierVolts);
        average += share * ((now + before) / kRectifierOhms + kIdle - average);  // twice the mean of the two
        before = now;
        dk.setOtaBias(ota, average);
    }
    // The cell's gain now, against a plain 20k into the summing node.
    double gain() const { return average / kUnity; }

private:
    static constexpr double kRectifierOhms = 10e3, kCellOhms = 20e3;
    static constexpr double kUnity = 140e-6;  // the average at which the cell is a plain 20k (A)
    // What is left with no signal: the rectifier's own input current and the pedal's noise. It
    // is what a compressor's gain stops at, 53 dB here.
    static constexpr double kIdle = 0.3e-6;
    static constexpr double kFar = 50.0;  // the OTA's Vt: 0.03 % off a straight line at 2.8 V

    int ota = -1;
    double seconds = 0.0, share = 0.0, before = 0.0, average = kIdle;
};

}  // namespace pedal
