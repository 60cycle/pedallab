// Where a lab's art is on this computer: a folder art/<Lab> with the files export_art.py wrote. The
// plugin holds only their manifest, so that the pictures ship once for every format of the lab
// (and on macOS for both kinds of processor). They are:
//
// - in the plugin's own bundle on Windows, which has one format, and in a developer's build, which
//   is copied by hand (PEDALLAB_ART_IN_BUNDLE in CMakeLists.txt)
// - else in a folder every format shares: the installers put them there (tools/installer/), as does
//   whoever installs a zip by hand (README.md)
//
// Only the pictures the plugin was built with fit it, those with the same manifest: any others
// have their controls, or how they look, somewhere else. All of them: a copy cut short is no art.
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

struct ArtFolder {
    enum class State { found, missing, otherVersion };  // otherVersion: there is some, none that fits
    State state = State::missing;
    juce::File folder;  // the lab's, if found
};

// A layer's picture in the folder.
juce::String artFrameName(const juce::String& layer, int frame);

// The shared art folders, first the one a zip's goes in by hand; none on Windows.
std::vector<juce::File> sharedArtFolders();
// Every place to look: the bundle this code runs from, then the shared folders.
std::vector<juce::File> artFolders();
// The first of `places` with the art of `lab` that has this very manifest, and every picture in it.
ArtFolder findArt(const juce::String& lab, const juce::MemoryBlock& manifest, const std::vector<juce::File>& places);
