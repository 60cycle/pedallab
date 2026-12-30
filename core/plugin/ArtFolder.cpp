#include "ArtFolder.h"

namespace {
// Every picture the manifest lists is in the folder (export_art.py names them).
bool isWhole(const juce::File& folder, const juce::MemoryBlock& manifest) {
    if (!folder.getChildFile("background.jxl").existsAsFile()) return false;
    const auto json = juce::JSON::parse(manifest.toString());
    const auto* layers = json["layers"].getDynamicObject();
    if (layers == nullptr) return false;
    for (const auto& layer : layers->getProperties())
        for (int i = 0; i < (int)layer.value["frames"]; ++i)
            if (!folder.getChildFile(artFrameName(layer.name.toString(), i)).existsAsFile()) return false;
    return true;
}
}  // namespace

juce::String artFrameName(const juce::String& layer, int frame) {
    return layer + "_" + juce::String(frame).paddedLeft('0', 3) + ".jxl";
}

// The folders here are also in tools/installer/macos.sh and get.sh, and in README.md.
std::vector<juce::File> sharedArtFolders() {
    std::vector<juce::File> folders;
#if JUCE_MAC
    for (const auto library : {juce::File::userApplicationDataDirectory, juce::File::commonApplicationDataDirectory})
        folders.push_back(juce::File::getSpecialLocation(library).getChildFile("Application Support/60 Cycle/PedalLab/art"));
#elif JUCE_LINUX
    // Not XDG_DATA_HOME: a DAW may have another than the shell that installed the art (in a Flatpak it
    // is the app's own), so the art goes to one place, as plugins do. The others are a distribution's.
    for (const auto* share : {"~/.local/share", "/usr/local/share", "/usr/share"})
        folders.push_back(juce::File(share).getChildFile("pedallab/art"));
#endif
    return folders;
}

std::vector<juce::File> artFolders() {
    // A VST3 or Audio Unit has its binary in Contents/<platform>/ and the rest in Contents/Resources/;
    // an LV2 is one folder, and so are the tools (editorshot).
    const auto binary = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    std::vector<juce::File> folders{binary.getParentDirectory().getSiblingFile("Resources").getChildFile("art"),
                                    binary.getSiblingFile("art")};
    for (const auto& f : sharedArtFolders()) folders.push_back(f);
    return folders;
}

ArtFolder findArt(const juce::String& lab, const juce::MemoryBlock& manifest, const std::vector<juce::File>& places) {
    ArtFolder art;
    for (const auto& place : places) {
        const auto folder = place.getChildFile(lab);
        juce::MemoryBlock there;
        if (!folder.getChildFile("manifest.json").loadFileAsData(there)) continue;
        if (there != manifest) art.state = ArtFolder::State::otherVersion;
        else if (isWhole(folder, manifest)) return {ArtFolder::State::found, folder};
    }
    return art;
}
