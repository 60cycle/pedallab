// EchoLab's factory presets: a few per model, in the models' order. The knobs by role
// (Parameters.h), mode 0 = up (chorus) and 1 = down (vibrato); the rest at the defaults, and the
// player's SOURCE and DRIVE left alone.
#include "PluginProcessor.h"

std::vector<FactoryPreset> EchoLabProcessor::factoryPresets() const {
    namespace id = params::id;
    constexpr float chorus = 0.0f, vibrato = 1.0f;
    return {
        {"Slapback", "dm2", {{id::time, 0.16f}, {id::repeats, 0.15f}, {id::mix, 0.7f}}},
        {"Thicker", "dm2", {{id::time, 0.03f}, {id::repeats, 0.1f}, {id::mix, 0.6f}}},
        {"Dark echoes", "dm2", {{id::time, 1.0f}, {id::repeats, 0.5f}, {id::mix, 0.55f}}},
        {"Edge of runaway", "dm2", {{id::time, 0.6f}, {id::repeats, 0.68f}, {id::mix, 0.6f}}},
        {"Clean echo", "memoryman", {{id::time, 0.65f}, {id::repeats, 0.5f}, {id::mix, 0.4f}, {id::depth, 0.0f}}},
        {"Chorus echoes", "memoryman",
         {{id::time, 0.6f}, {id::repeats, 0.55f}, {id::mix, 0.45f}, {id::depth, 0.5f}, {id::mode, chorus}}},
        {"Short chorus", "memoryman",
         {{id::time, 0.0f}, {id::repeats, 0.2f}, {id::mix, 0.5f}, {id::depth, 0.6f}, {id::mode, chorus}}},
        {"Vibrato alone", "memoryman",
         {{id::time, 0.0f}, {id::repeats, 0.0f}, {id::mix, 1.0f}, {id::depth, 0.8f}, {id::mode, vibrato}}},
        {"Half a second", "memoryman",
         {{id::time, 1.0f}, {id::repeats, 0.65f}, {id::mix, 0.45f}, {id::depth, 0.25f}, {id::mode, chorus}}},
        {"Tape slapback", "echoplex", {{id::time, 0.11f}, {id::repeats, 0.25f}, {id::mix, 0.45f}, {id::depth, 0.3f}}},
        {"Long tape", "echoplex", {{id::time, 0.65f}, {id::repeats, 0.65f}, {id::mix, 0.4f}, {id::depth, 0.3f}}},
        {"Hot recording", "echoplex",
         {{id::time, 0.45f}, {id::repeats, 0.6f}, {id::mix, 0.35f}, {id::gain, 0.85f}, {id::depth, 0.3f}}},
        {"Worn transport", "echoplex", {{id::time, 0.6f}, {id::repeats, 0.6f}, {id::mix, 0.5f}, {id::depth, 0.9f}}},
        {"Preamp alone", "echoplex", {{id::repeats, 0.0f}, {id::mix, 0.0f}}},
    };
}
