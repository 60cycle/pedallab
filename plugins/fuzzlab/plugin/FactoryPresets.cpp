// FuzzLab's factory presets: a few per model, in the models' order. The pedal's knobs by role
// (Parameters.h: volume = the model's level or boost, fuzz = its gain, tone); the rest at the
// defaults, and the player's SOURCE and DRIVE left alone.
#include "PluginProcessor.h"

std::vector<FactoryPreset> FuzzLabProcessor::factoryPresets() const {
    namespace id = params::id;
    return {
        {"Bright fuzz lead", "fuzzface_si", {{id::volume, 0.7f}, {id::fuzz, 1.0f}}},
        {"Edge of fuzz", "fuzzface_si", {{id::volume, 0.75f}, {id::fuzz, 0.4f}}},
        {"Warm fuzz", "fuzzface_ge", {{id::volume, 0.7f}, {id::fuzz, 1.0f}}},
        {"Volume-knob cleanup", "fuzzface_ge", {{id::volume, 0.75f}, {id::fuzz, 1.0f}, {id::guitarVolume, 0.55f}}},
        {"Treble boost", "rangemaster", {{id::volume, 1.0f}}},
        {"Mild boost", "rangemaster", {{id::volume, 0.5f}}},
        {"Full attack", "tonebender_mk2", {{id::volume, 0.7f}, {id::fuzz, 1.0f}}},
        {"Medium attack", "tonebender_mk2", {{id::volume, 0.75f}, {id::fuzz, 0.55f}}},
        {"Muff doom wall", "bigmuff", {{id::volume, 0.6f}, {id::fuzz, 1.0f}, {id::tone, 0.2f}}},
        {"Sustain lead", "bigmuff", {{id::volume, 0.6f}, {id::fuzz, 0.75f}, {id::tone, 0.6f}}},
        {"Scooped chug", "bigmuff", {{id::volume, 0.6f}, {id::fuzz, 0.65f}, {id::tone, 0.45f}}},
        {"Octave up ring", "octavia", {{id::volume, 0.7f}, {id::fuzz, 1.0f}}},
        {"Softer octave", "octavia", {{id::volume, 0.75f}, {id::fuzz, 0.5f}}},
    };
}
