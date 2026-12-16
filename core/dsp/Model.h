// What the labs' models (WahModel, FuzzModel, PhaseModel) and their engines have in common: the
// knobs, the probes the Guts panel shows, and finding a model by its id.
#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

#include "Pot.h"

namespace pedal {

// A knob on the pedal: a pot in the circuit (added with addPot or addRheostat) whose position is
// taper(rotation, taper) (Pot.h), so rotation 1, fully clockwise, puts the wiper at end B.
struct KnobSpec {
    const char* name = nullptr;  // nullptr: the model has no such knob
    double ohms = 0.0;
    double taper = kLinear;
    double rotation = 0.5;  // where the knob starts

    // The pot's position at this rotation.
    double toPot(double r) const { return pedal::taper(r, taper); }
};

// Where each of `knobs` starts (KnobSpec::rotation).
template <size_t N>
std::array<double, N> startRotations(const std::array<KnobSpec, N>& knobs) {
    std::array<double, N> r{};
    for (size_t k = 0; k < N; ++k) r[k] = knobs[k].rotation;
    return r;
}

// A node whose DC voltage the Guts panel shows: what a builder measures to set a pedal up. In an
// audio path of several circuits (PhaseLab's), `stage` is the circuit it is in.
struct Probe {
    const char* name = nullptr;  // nullptr: unused slot
    int node = -1;
    int stage = 0;
};

// A probe's DC voltage at the operating point.
struct BiasPoint {
    const char* name = nullptr;  // nullptr: unused slot
    double volts = 0.0;
};

// The model with this id among `all` (a lab's models::all()); nullptr if none.
template <class Model>
const Model* findModel(std::span<const Model* const> all, std::string_view id) {
    for (const Model* m : all)
        if (id == m->id) return m;
    return nullptr;
}

}  // namespace pedal
