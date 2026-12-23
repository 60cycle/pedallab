// Whether this is a developer's build, "<Lab> Dev" (PEDALLAB_DEV in CMakeLists.txt), which
// installs beside the release: the top bar says DEV and its version ends in -dev ("0.1.0-dev"
// counts as 0.1.0 when a newer release is looked for). The lab inside is the same: its name (PEDALLAB_LAB_NAME, "PhaseLab")
// names its presets folder, so it shares them with the release.
#pragma once

#ifndef PEDALLAB_DEV
#define PEDALLAB_DEV 0
#endif
#ifndef PEDALLAB_LAB_NAME
#define PEDALLAB_LAB_NAME JucePlugin_Name
#endif

namespace build {
constexpr bool kDev = PEDALLAB_DEV != 0;
}  // namespace build
