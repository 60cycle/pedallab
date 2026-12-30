# Third-party components

PedalLab's own code (WahLab, FuzzLab, PhaseLab, CompLab, SpringLab, EchoLab and the shared core) is licensed under the GNU General Public
License, version 3 or later (`LICENSE`). A built plugin also contains the components below, so a
binary is distributed as a whole under the GNU Affero General Public License, version 3
(`LICENSE-AGPL-3.0`).

Every binary download carries a `licenses/` folder with the full licence text of each component.
`tools/collect-licenses.sh` fills that folder, from this repository and from the JUCE and libjxl checkouts CMake fetched.

## Linked into the plugin

| Component | Version | Licence | Source |
|---|---|---|---|
| JUCE framework | 9.0.7 | AGPL-3.0 | https://github.com/juce-framework/JUCE |
| VST 3 SDK (bundled with JUCE) | as bundled | MIT, © Steinberg Media Technologies GmbH | https://github.com/steinbergmedia/vst3sdk |
| Audio Unit SDK (bundled with JUCE; macOS builds only) | as bundled | Apache-2.0, © Apple Inc. | https://github.com/apple/AudioUnitSDK |
| LV2 headers (bundled with JUCE; Linux builds only) | as bundled | ISC, © Steve Harris, David Robillard | https://lv2plug.in |
| HarfBuzz (bundled with JUCE) | as bundled | Old MIT | https://github.com/harfbuzz/harfbuzz |
| SheenBidi (bundled with JUCE) | as bundled | Apache-2.0 | https://github.com/Tehreer/SheenBidi |
| LunaSVG and PlutoVG (bundled with JUCE) | as bundled | MIT | https://github.com/sammycage/lunasvg |
| libpng (bundled with JUCE) | as bundled | libpng / zlib | http://www.libpng.org |
| IJG JPEG library (bundled with JUCE) | as bundled | Independent JPEG Group licence | https://www.ijg.org |
| zlib (bundled with JUCE) | as bundled | zlib | https://zlib.net |
| libjxl (its decoder: the editor's art is JPEG XL) | 0.13.0 | BSD-3-Clause, with a patent grant (`PATENTS`) | https://github.com/libjxl/libjxl |
| Highway (bundled with libjxl) | as bundled | BSD-3-Clause (or Apache-2.0) | https://github.com/google/highway |
| Brotli decoder (bundled with libjxl) | as bundled | MIT | https://github.com/google/brotli |
| Arm Optimized Routines (its `exp`, taken over in `core/dsp/Exp.h`; Linux builds only) | parts of `math/exp.c` and `math/exp_data.c` | MIT, © Arm Limited (`core/dsp/Exp.LICENSE.txt`) | https://github.com/ARM-software/optimized-routines |
| Arm Optimized Routines (its `pow`, taken over in `core/dsp/Pow.h`; Linux builds only) | parts of `math/pow.c` and `math/pow_log_data.c` | MIT, © Arm Limited (`core/dsp/Exp.LICENSE.txt`) | https://github.com/ARM-software/optimized-routines |
| Sun's `log1p` as the GNU C Library has it (taken over in `core/dsp/Log1p.h`; Linux builds only) | parts of `s_log1p.c` | freely granted with its notice, © Sun Microsystems (`core/dsp/Log1p.LICENSE.txt`) | https://sourceware.org/glibc/ |
| Sun's `tanh`, `cosh` and `expm1` as the GNU C Library has them (taken over in `core/dsp/Tanh.h`; Linux builds only) | parts of `s_tanh.c`, `e_cosh.c` and `s_expm1.c` | freely granted with its notice, © Sun Microsystems (`core/dsp/Log1p.LICENSE.txt`) | https://sourceware.org/glibc/ |

This software is based in part on the work of the Independent JPEG Group.

JUCE's FLAC, Ogg Vorbis, Opus and WebP codecs are turned off (each plugin's `CMakeLists.txt`) and are not in the binaries.

## Used at run time, not included

- **Linux:** the system's FreeType and Fontconfig libraries, and libcurl if it is installed (loaded only
  when the settings check for a newer release).

## Circuits

The wah models are built from published schematics; `plugins/wahlab/reference/collected/README.md` and the header
of each `plugins/wahlab/reference/spice/*.lib` name the source. The guitarix schematics are GPL-2.0-or-later.
The fuzz models are built from published schematics and traces of original units, named in the header of
each `plugins/fuzzlab/reference/spice/*.lib`; the compressors likewise, in
`plugins/complab/reference/spice/*.lib`, and the spring reverbs in `plugins/springlab/reference/spice/*.lib`
(their pans in `plugins/springlab/dsp/Tank.h`) and the echoes in `plugins/echolab/reference/spice/*.lib`. Each transistor and diode model in `core/spice/transistors.lib`
names its source.

## Trademarks

VST is a registered trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.
Pedal names are trademarks of their respective owners, who are not associated or affiliated with PedalLab
and do not endorse it.
