// PhaseLab's factory presets: a few per model, in the models' order. The knobs by role
// (Parameters.h: speed, depth = the model's Depth or Intensity), mode 0 = up (Script, Normal,
// Chorus) and 1 = down (Block, Color, Vibrato); the rest at the defaults, and the player's SOURCE
// and DRIVE left alone.
#include "PluginProcessor.h"

std::vector<FactoryPreset> PhaseLabProcessor::factoryPresets() const {
    namespace id = params::id;
    return {
        {"Script swirl", "phase90", {{id::speed, 0.35f}, {id::mode, 0}}},
        {"Block jet", "phase90", {{id::speed, 0.2f}, {id::mode, 1}}},
        {"Fast warble", "phase90", {{id::speed, 0.75f}, {id::mode, 1}}},
        {"Slow shimmer", "phase45", {{id::speed, 0.25f}}},
        {"Fast throb", "phase45", {{id::speed, 0.7f}}},
        {"Chorale throb", "univibe", {{id::speed, 0.45f}, {id::depth, 0.8f}, {id::mode, 0}}},
        {"Slow vibrato", "univibe", {{id::speed, 0.25f}, {id::depth, 0.9f}, {id::mode, 1}}},
        {"Slow whoosh", "smallstone", {{id::speed, 0.3f}, {id::mode, 0}}},
        {"Color jet", "smallstone", {{id::speed, 0.25f}, {id::mode, 1}}},
        {"Choppy trem", "tremulator", {{id::speed, 0.7f}, {id::depth, 1.0f}}},
        {"Slow throb", "tremulator", {{id::speed, 0.3f}, {id::depth, 0.6f}}},
    };
}
