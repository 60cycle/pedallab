#include "Source.h"

#include <algorithm>
#include <cmath>

namespace pedal {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDiLoad = 1e6;  // audio interface instrument input
}  // namespace

PickupModel pickup(Source s) {
    switch (s) {
        case Source::SingleCoil: return {6e3, 2.5, 400e-12, 250e3};
        case Source::Humbucker: return {8e3, 4.0, 500e-12, 500e3};
        default: return {};
    }
}

Guitar addGuitar(DKCircuit& dk, int src, Source s, bool volumePot) {
    if (s == Source::Line) return {src, {}};
    const PickupModel pu = pickup(s);
    const int p1 = dk.addNode();
    int coil = dk.addNode();
    Guitar g;
    g.jack = coil;
    dk.addResistor(src, p1, pu.r);
    dk.addInductor(p1, coil, pu.l);
    if (volumePot) {
        // all of the capacitance at the jack: most of it is the cable's
        g.jack = dk.addNode();
        g.volume = addPot(dk, coil, g.jack, DKCircuit::ground, pu.volumeOhms);
    }
    dk.addCapacitor(g.jack, DKCircuit::ground, pu.c);
    return g;
}

// Inverse of the pickup's response into the DI load:
//   H_di(s) = 1 / ((1 + R/Rl) + s (L/Rl + R C) + s^2 L C)
// regularised by a double pole at 20 kHz so the inverse is realisable.
void DiCompensation::design(double fs, const PickupModel& pu) {
    const double n0 = 1.0 + pu.r / kDiLoad, n1 = pu.l / kDiLoad + pu.r * pu.c, n2 = pu.l * pu.c;
    const double wc = 2.0 * kPi * 20e3;
    const double d0 = 1.0, d1 = 2.0 / wc, d2 = 1.0 / (wc * wc);
    const double w0 = 1.0 / std::sqrt(pu.l * pu.c);  // prewarp at the pickup resonance
    const double K = w0 / std::tan(std::min(w0 / (2.0 * fs), 1.4));
    const double K2 = K * K;
    const double a0 = d0 + d1 * K + d2 * K2;
    b0 = (n0 + n1 * K + n2 * K2) / a0;
    b1 = (2.0 * n0 - 2.0 * n2 * K2) / a0;
    b2 = (n0 - n1 * K + n2 * K2) / a0;
    a1 = (2.0 * d0 - 2.0 * d2 * K2) / a0;
    a2 = (d0 - d1 * K + d2 * K2) / a0;
    reset();
}

}  // namespace pedal
