// SpringLab's factory presets: a few per model, in the models' order. The unit's knobs by role
// (Parameters.h) and its pan (reverb::pans() by number); the rest at the defaults, and the player's
// SOURCE and DRIVE left alone.
#include "PluginProcessor.h"

std::vector<FactoryPreset> SpringLabProcessor::factoryPresets() const {
    namespace id = params::id;
    constexpr float short2 = 0.0f, long2 = 1.0f, short3 = 2.0f, long3 = 3.0f;
    return {
        {"Surf drip", "reverb6g15", {{id::dwell, 0.8f}, {id::mix, 0.6f}, {id::tone, 0.7f}, {id::tank, long2}}},
        {"Just a splash", "reverb6g15", {{id::dwell, 0.4f}, {id::mix, 0.3f}, {id::tone, 0.5f}, {id::tank, long2}}},
        {"Dark cave", "reverb6g15", {{id::dwell, 0.7f}, {id::mix, 0.7f}, {id::tone, 0.2f}, {id::tank, long3}}},
        {"Small pan twang", "reverb6g15", {{id::dwell, 0.6f}, {id::mix, 0.5f}, {id::tone, 0.6f}, {id::tank, short2}}},
        {"Three springs, smooth", "reverb6g15", {{id::dwell, 0.5f}, {id::mix, 0.45f}, {id::tone, 0.5f}, {id::tank, short3}}},
        {"Amp reverb on 3", "princeton", {{id::mix, 0.3f}, {id::tank, long2}}},
        {"Amp reverb on 6", "princeton", {{id::mix, 0.6f}, {id::tank, long2}}},
        {"Drowned", "princeton", {{id::mix, 1.0f}, {id::tank, long3}}},
        {"Short and tight", "princeton", {{id::mix, 0.45f}, {id::tank, short2}}},
    };
}
