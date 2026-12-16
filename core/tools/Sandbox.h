// The tools' own 60 Cycle folder (MakerFolder.h): a new, empty one for the run, removed at its end.
// plugintest, pedaltest, presettest and editorshot then never read or write yours (your presets,
// your expression pedal's setup, the support card's sessions) and give the same result on any
// machine.
#pragma once

#include <juce_core/juce_core.h>

#include <cstdlib>

namespace tools {

struct Sandbox {
    const juce::File folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getChildFile("pedallab-" + juce::Uuid().toString());
    Sandbox() {
        folder.createDirectory();
#if JUCE_WINDOWS
        _putenv_s("PEDALLAB_HOME", folder.getFullPathName().toRawUTF8());
#else
        setenv("PEDALLAB_HOME", folder.getFullPathName().toRawUTF8(), 1);
#endif
    }
    ~Sandbox() { folder.deleteRecursively(); }
};

}  // namespace tools
