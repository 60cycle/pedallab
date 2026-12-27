#!/usr/bin/env bash
# Fills a folder with the licence texts that must go with every lab's binaries:
#   tools/collect-licenses.sh <folder> [<build folder>]
# Run it after CMake has fetched JUCE and libjxl into <build folder>/_deps (default: build).
set -euo pipefail

out=${1:?usage: collect-licenses.sh <folder> [<build folder>]}
root=$(cd "$(dirname "$0")/.." && pwd)
build=${2:-$root/build}
juce=$build/_deps/juce-src
mods=$juce/modules
jxl=$build/_deps/libjxl-src

mkdir -p "$out"

# name in the folder <- file in the source tree
put() { cp "$2" "$out/$1"; }

put LICENSE "$root/LICENSE"
put LICENSE-AGPL-3.0 "$root/LICENSE-AGPL-3.0"
put THIRD-PARTY-NOTICES.md "$root/THIRD-PARTY-NOTICES.md"

put JUCE-LICENSE.md "$juce/LICENSE.md"
put VST3-SDK-LICENSE.txt "$mods/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt"
put HarfBuzz-COPYING.txt "$mods/juce_graphics/fonts/harfbuzz/COPYING"
put SheenBidi-LICENSE.txt "$mods/juce_graphics/unicode/sheenbidi/LICENSE"
put LunaSVG-LICENSE.txt "$mods/juce_graphics/drawables/lunasvg/LICENSE"
put PlutoVG-LICENSE.txt "$mods/juce_graphics/drawables/lunasvg/plutovg/LICENSE"
put libpng-LICENSE.txt "$mods/juce_graphics/image_formats/pnglib/LICENSE"
put IJG-JPEG-README.txt "$mods/juce_graphics/image_formats/jpglib/README"
put zlib-LICENSE.txt "$mods/juce_core/zip/zlib/LICENSE"
put libjxl-LICENSE.txt "$jxl/LICENSE"
put libjxl-PATENTS.txt "$jxl/PATENTS"
put Highway-LICENSE-BSD3.txt "$jxl/third_party/highway/LICENSE-BSD3"
put Brotli-LICENSE.txt "$jxl/third_party/brotli/LICENSE"

# macOS builds have the Audio Unit, which is built on Apple's Audio Unit SDK
if [ "$(uname)" = "Darwin" ]; then
	put AudioUnitSDK-LICENSE.txt "$mods/juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt"
fi
# Linux builds have the LV2 plugin, which is built on the LV2 headers, and Arm's exp (core/dsp/Exp.h)
# and pow (Pow.h) and Sun's log1p (Log1p.h) and tanh and cosh (Tanh.h)
if [ "$(uname)" = "Linux" ]; then
	put LV2-COPYING.txt "$mods/juce_audio_processors_headless/format_types/LV2_SDK/lv2/COPYING"
	put Arm-Optimized-Routines-LICENSE.txt "$root/core/dsp/Exp.LICENSE.txt"
	put Sun-log1p-LICENSE.txt "$root/core/dsp/Log1p.LICENSE.txt"
fi

echo "licences collected in $out"
