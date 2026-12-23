// CompLab's factory presets: a few per model, in the models' order. The pedal's knobs by role
// (Parameters.h: volume = the model's level, sustain = its sensitivity); the rest at the defaults,
// and the player's SOURCE and DRIVE left alone.
#include "PluginProcessor.h"

std::vector<FactoryPreset> CompLabProcessor::factoryPresets() const {
    namespace id = params::id;
    return {
        {"Funk snap", "dynacomp", {{id::volume, 0.5f}, {id::sustain, 0.55f}}},
        {"Country squash", "dynacomp", {{id::volume, 0.5f}, {id::sustain, 0.85f}}},
        {"Endless lead", "dynacomp", {{id::volume, 0.5f}, {id::sustain, 1.0f}}},
        {"Gentle evener", "ross", {{id::volume, 0.5f}, {id::sustain, 0.3f}}},
        {"Smooth sustain", "ross", {{id::volume, 0.5f}, {id::sustain, 0.7f}}},
        {"Slide sustain", "ross", {{id::volume, 0.5f}, {id::sustain, 1.0f}}},
        {"Studio squeeze", "squeezer", {{id::volume, 0.5f}}},
        {"Squeezed boost", "squeezer", {{id::volume, 1.0f}}},
        {"Clear and even", "diamond", {{id::volume, 0.5f}, {id::sustain, 0.4f}, {id::eq, 0.5f}}},
        {"Bright chime", "diamond", {{id::volume, 0.5f}, {id::sustain, 0.6f}, {id::eq, 0.65f}}},
        {"Warm and round", "diamond", {{id::volume, 0.5f}, {id::sustain, 0.7f}, {id::eq, 0.35f}}},
    };
}
