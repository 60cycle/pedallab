#include "MakerFolder.h"

juce::File makerFolder() {
    // the tools' own (Sandbox.h), so a test run never touches yours
    if (const auto home = juce::SystemStats::getEnvironmentVariable("PEDALLAB_HOME", {}); home.isNotEmpty())
        return juce::File(home);
    auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    base = base.getChildFile("Application Support");
#endif
    return base.getChildFile("60 Cycle");
}

std::unique_ptr<juce::PropertiesFile> makerSettings(const juce::String& name) {
    static juce::InterProcessLock lock("PedalLabSettings");
    juce::PropertiesFile::Options options;
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    options.millisecondsBeforeSaving = -1;  // saved when asked
    options.processLock = &lock;
    const auto folder = makerFolder();
    folder.createDirectory();
    return std::make_unique<juce::PropertiesFile>(folder.getChildFile(name + ".settings"), options);
}
