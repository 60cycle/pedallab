// What drives a pedal's input: a buffered signal, or a passive guitar on a cable.
// The same for every model of every pedal.
#pragma once

#include <optional>

#include "DKCircuit.h"
#include "Pot.h"

namespace pedal {

enum class Source {
    Line,        // ideal voltage source: a buffered signal (a buffered pedal, or a pedal in front)
    SingleCoil,  // passive single-coil guitar plugged straight into the pedal
    Humbucker,   // passive humbucker plugged straight into the pedal
};

// Pickup DC resistance, inductance, and pickup + cable capacitance; and the guitar's volume pot.
struct PickupModel { double r = 0, l = 0, c = 0, volumeOhms = 0; };

// Typical values including ~3 m of cable. All zero for Source::Line.
PickupModel pickup(Source s);

// The guitar in a netlist: the pickup (r and l from `src`), with the guitar's volume pot
// after it if asked for, and the pickup's and the cable's capacitance at the jack. `src` is
// the pickup's open-circuit voltage. Source::Line: the jack is `src`.
struct Guitar {
    int jack = -1;
    Pot volume;  // wiperToA -1 when there is none; an audio pot of PickupModel::volumeOhms
};
Guitar addGuitar(DKCircuit& dk, int src, Source s, bool volumePot = false);

// A DI recording already contains the pickup's response into the interface's 1 Mohm
// input. This filter undoes it, so the circuit sees the pickup's open-circuit voltage.
class DiCompensation {
public:
    void design(double sampleRate, const PickupModel& pickup);
    void reset() { z1 = z2 = 0.0; }
    double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

private:
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
};

// How a lab's engine (wah::Wah, fuzz::Fuzz, phase::Phaser) is prepared.
template <class PartValues>
struct EngineConfig {
    Source source = Source::SingleCoil;
    // With a pickup source, undo the pickup response already in a DI recording
    // (see DiCompensation). Off: the input is taken as the pickup's own voltage.
    bool diCompensation = true;
    // The model's part values (its `parts`, in order); the model's own if not set.
    std::optional<PartValues> parts;
};

// What an engine does to its input before the circuit: with a pickup source and
// diCompensation, DiCompensation; otherwise nothing.
class InputStage {
public:
    void prepare(double sampleRate, Source s, bool diCompensation) {
        on = s != Source::Line && diCompensation;
        if (on) comp.design(sampleRate, pickup(s));
    }
    double process(double x) { return on ? comp.process(x) : x; }

private:
    DiCompensation comp;
    bool on = false;
};

}  // namespace pedal
