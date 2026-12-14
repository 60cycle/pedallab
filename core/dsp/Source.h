// What drives the wah's input: a buffered signal, or a passive guitar on a cable.
// The same for every wah model.
#pragma once

namespace wah {

enum class Source {
    Line,        // ideal voltage source: a buffered signal (a buffered wah, or a pedal in front)
    SingleCoil,  // passive single-coil guitar plugged straight into the wah
    Humbucker,   // passive humbucker plugged straight into the wah
};

// Pickup DC resistance, inductance, and pickup + cable capacitance.
struct PickupModel { double r = 0, l = 0, c = 0; };

// Typical values including ~3 m of cable. All zero for Source::Line.
PickupModel pickup(Source s);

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

}  // namespace wah
