// WahLab's factory presets: a few per model, in the models' order. Values in the parameters' own
// units (Parameters.cpp): response and auto by index (Original, Even, Linear, Fast heel, Fast toe;
// Off, Envelope, LFO), attack and release in ms, rate in Hz, boost in dB; the rest at the
// defaults, and the player's SOURCE and DRIVE left alone.
#include "PluginProcessor.h"

std::vector<FactoryPreset> WahLabProcessor::factoryPresets() const {
    namespace id = params::id;
    return {
        {"Classic sweep", "gcb95", {}},
        {"Shaft-style funk", "gcb95",
         {{id::autoMode, 1}, {id::sens, 6.5f}, {id::depth, 1.0f}, {id::attack, 4.0f}, {id::release, 140.0f},
          {id::q, 0.15f}}},
        {"Half-cocked lead", "gcb95", {{id::pedal, 0.62f}, {id::q, 0.3f}, {id::boost, 1}, {id::boostDb, 5.0f}}},
        {"Sixties cry", "v847", {{id::response, 1}}},
        {"Slow LFO sweep", "v847", {{id::autoMode, 2}, {id::rate, 0.5f}, {id::depth, 0.9f}}},
        {"Throaty sweep", "colorsound", {{id::q, 0.25f}, {id::range, -2.0f}}},
        {"Envelope quack", "boomerang",
         {{id::autoMode, 1}, {id::sens, 7.0f}, {id::depth, 1.0f}, {id::attack, 3.0f}, {id::release, 90.0f},
          {id::q, 0.3f}}},
        {"Wide sweep", "badhorsie2", {{id::response, 1}}},
        {"Fixed contour", "badhorsie2contour", {{id::contour, 0.4f}}},
    };
}
