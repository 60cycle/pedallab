// 60 Cycle's folder: each lab's own (its presets) and what every lab shares (the expression
// pedal's setup, the support card's sessions). PEDALLAB_HOME moves it: the tools give each run a
// new, empty one (Sandbox.h).
#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <memory>

juce::File makerFolder();
// A settings file there, every instance's (`name`.settings): read fresh each time, as other
// instances write it too, and saved only when asked (saveIfNeeded).
std::unique_ptr<juce::PropertiesFile> makerSettings(const juce::String& name);
