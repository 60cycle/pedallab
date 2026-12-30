// Checks finding a lab's art (ArtFolder.h): in the first place that has the pictures the plugin was
// built with, passing over another version's and a copy cut short, and what it says when there are
// none. No host reaches it: a plugin whose art is missing opens all the same.
//
//   arttest                           on made-up folders, in the run's own (Sandbox.h)
//   arttest <Lab> <manifest.json>...  this computer's shared folders: each lab's art is installed,
//                                     the one with this manifest
#include <cstdio>
#include <cstring>

#include "ArtFolder.h"
#include "Checks.h"
#include "Sandbox.h"

using tools::check;

namespace {

using State = ArtFolder::State;

juce::MemoryBlock bytes(const char* text) { return {text, std::strlen(text)}; }

constexpr const char* kMine = R"({"layers": {"display": {"rect": [0, 0, 1, 1]}, "knob": {"frames": 2}}})";
constexpr const char* kOther = R"({"layers": {"knob": {"frames": 1}}})";

// A lab's art there: the manifest and the pictures of kMine.
void put(const juce::File& place, const char* lab, const char* manifest) {
    const auto folder = place.getChildFile(lab);
    folder.createDirectory();
    folder.getChildFile("manifest.json").replaceWithText(manifest);
    for (const auto* picture : {"background.jxl", "knob_000.jxl", "knob_001.jxl"}) folder.getChildFile(picture).create();
}

void checkFinding() {
    const tools::Sandbox sandbox;
    const auto mine = bytes(kMine);
    const std::vector<juce::File> places{sandbox.folder.getChildFile("bundle/art"), sandbox.folder.getChildFile("user/art"),
                                         sandbox.folder.getChildFile("system/art")};
    const auto find = [&] { return findArt("WahLab", mine, places); };

    std::printf("Finding the art:\n");
    check(find().state == State::missing, "no folder at all: missing");
    put(places[1], "FuzzLab", kMine);
    check(find().state == State::missing, "only another lab's: missing");
    places[1].getChildFile("WahLab").createDirectory();
    check(find().state == State::missing, "an empty folder: missing");
    put(places[1], "WahLab", kOther);
    check(find().state == State::otherVersion && find().folder == juce::File(), "another version's: said so, not used");
    put(places[2], "WahLab", kMine);
    check(find().state == State::found && find().folder == places[2].getChildFile("WahLab"),
          "passes over another version's for its own in a later place");
    put(places[1], "WahLab", kMine);
    check(find().folder == places[1].getChildFile("WahLab"), "the first of two that fit");
    put(places[0], "WahLab", kMine);
    check(find().folder == places[0].getChildFile("WahLab"), "the bundle's own before any shared");
    places[0].getChildFile("WahLab/knob_001.jxl").deleteFile();
    check(find().folder == places[1].getChildFile("WahLab"), "passes over one with a frame missing");
    places[1].getChildFile("WahLab/background.jxl").deleteFile();
    places[2].deleteRecursively();
    check(find().state == State::missing && find().folder == juce::File(), "only copies cut short: missing");
}

void checkInstalled(const juce::String& lab, const char* manifestPath) {
    juce::MemoryBlock manifest;
    check(juce::File::getCurrentWorkingDirectory().getChildFile(manifestPath).loadFileAsData(manifest),
          lab + "'s manifest reads");
    const auto art = findArt(lab, manifest, sharedArtFolders());
    check(art.state == State::found, lab + (art.state == State::found          ? "'s art is in " + art.folder.getFullPathName()
                                            : art.state == State::otherVersion ? juce::String("'s art is another version's")
                                                                               : juce::String("'s art is missing, or not whole")));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 1) checkFinding();
    for (int i = 1; i + 1 < argc; i += 2) checkInstalled(argv[i], argv[i + 1]);
    return tools::finish();
}
