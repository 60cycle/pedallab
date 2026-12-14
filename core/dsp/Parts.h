// Part values a plugin's Guts panel may change, for dialing a model in by ear.
#pragma once

namespace pedal {

// A part value that can be changed without editing the model: its name, the model's value,
// and the range it may take (in `unit`; the model's build function converts).
struct PartSpec {
    const char* name = nullptr;  // nullptr: unused slot
    double value = 0.0, min = 0.0, max = 0.0;
    const char* unit = "";
};

}  // namespace pedal
