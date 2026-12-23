// Part values a plugin's Guts panel may change, for dialing a model in by ear.
#pragma once

#include <array>
#include <cstddef>

namespace pedal {

// A part value that can be changed without editing the model: its key, its name, the model's
// value, and the range it may take (in `unit`; the model's build function converts).
struct PartSpec {
    // What its value is saved by (in a project and a preset): unique in its model, a valid XML
    // name, and never changed once released, so saved values keep to their part when parts are
    // added, reordered or renamed.
    const char* key = nullptr;
    const char* name = nullptr;  // nullptr: unused slot
    double value = 0.0, min = 0.0, max = 0.0;
    const char* unit = "";
};

// A model's own values of its `parts`, in order (0 in the unused slots).
template <size_t N>
std::array<double, N> defaultParts(const std::array<PartSpec, N>& parts) {
    std::array<double, N> v{};
    for (size_t i = 0; i < N; ++i) v[i] = parts[i].value;
    return v;
}

// How many of `parts` a model uses: those before the first unused slot.
template <size_t N>
int numParts(const std::array<PartSpec, N>& parts) {
    int n = 0;
    while (n < (int)N && parts[(size_t)n].name != nullptr) ++n;
    return n;
}

}  // namespace pedal
