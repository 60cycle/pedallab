// A test tool's checks (plugintest, pedaltest, presettest): each printed as it is made, pass or FAIL, and the
// failures counted for the tool's exit code.
#pragma once

#include <juce_core/juce_core.h>

#include <cstdio>

namespace tools {

inline int failures = 0;

inline void check(bool ok, const juce::String& what) {
    std::printf("  [%s] %s\n", ok ? "pass" : "FAIL", what.toRawUTF8());
    if (!ok) ++failures;
}

// "All checks passed." or how many failed; the exit code.
inline int finish() {
    std::printf(failures == 0 ? "All checks passed.\n" : "%d check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}

}  // namespace tools
