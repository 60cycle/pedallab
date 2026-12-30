<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/pedallab-logo-light.svg">
    <img src="docs/images/pedallab-logo-dark.svg" alt="PedalLab" width="480">
  </picture>
</h1>

<h3>Classic guitar pedals as free plugins,<br>each one rebuilt from its real circuit.</h3>

<p>
  <a href="https://github.com/60cycle/pedallab/releases"><img src="https://img.shields.io/badge/Download-free-2ea44f?style=for-the-badge&logo=github&logoColor=white" alt="Download"></a>
</p>

<p>
  <img src="https://img.shields.io/badge/VST3%20%C2%B7%20Audio%20Unit%20%C2%B7%20LV2-30363d?style=flat-square" alt="VST3, Audio Unit and LV2">
  <img src="https://img.shields.io/badge/Windows%20%C2%B7%20macOS%20%C2%B7%20Linux-30363d?style=flat-square" alt="Windows, macOS and Linux">
  <img src="https://img.shields.io/badge/license-GPL--3.0-30363d?style=flat-square" alt="GPL-3.0 license">
</p>

[The pedals](#the-pedals) · [Download](#download) · [How it works](#how-it-works) · [CPU use](bench/README.md) · [For developers](#for-developers) · [License](#license)

</div>

<br>

## The pedals

<table>
  <tr>
    <td width="50%" align="center" valign="middle">
      <a href="plugins/wahlab/README.md"><img src="docs/images/wahlab.jpg" alt="The WahLab plugin: a black wah pedal with its rocker" width="100%"></a>
    </td>
    <td width="50%" align="center" valign="middle">
      <a href="plugins/fuzzlab/README.md"><img src="docs/images/fuzzlab.jpg" alt="The FuzzLab plugin: a red fuzz pedal" width="100%"></a>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <h3><a href="plugins/wahlab/README.md">WahLab</a></h3>
      <p>Six classic wahs: Cry Baby, Vox, Colorsound, Maestro Boomerang and Morley Bad Horsie 2, with and without Contour.</p>
    </td>
    <td width="50%" align="center" valign="top">
      <h3><a href="plugins/fuzzlab/README.md">FuzzLab</a></h3>
      <p>Six fuzzes: Fuzz Face (silicon and germanium), Rangemaster, Tone Bender, Big Muff and Octavia.</p>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="middle">
      <a href="plugins/phaselab/README.md"><img src="docs/images/phaselab.jpg" alt="The PhaseLab plugin: a purple phaser pedal with its speed pedal" width="100%"></a>
    </td>
    <td width="50%" align="center" valign="middle">
      <a href="plugins/complab/README.md"><img src="docs/images/complab.jpg" alt="The CompLab plugin: a petrol compressor pedal" width="100%"></a>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <h3><a href="plugins/phaselab/README.md">PhaseLab</a></h3>
      <p>The Phase 90 (Script and Block), the Phase 45, the Uni-Vibe, the Small Stone and the Demeter Tremulator.</p>
    </td>
    <td width="50%" align="center" valign="top">
      <h3><a href="plugins/complab/README.md">CompLab</a></h3>
      <p>Four compressors: the Dyna Comp, the Ross, the Orange Squeezer and the Diamond.</p>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="middle">
      <a href="plugins/springlab/README.md"><img src="docs/images/springlab.jpg" alt="The SpringLab plugin: a brown tolex spring reverb unit with its tubes and its spring tank" width="100%"></a>
    </td>
    <td width="50%" align="center" valign="middle">
      <a href="plugins/echolab/README.md"><img src="docs/images/echolab.jpg" alt="The EchoLab plugin: a wide silver echo pedal with a lamp for each of eight repeats" width="100%"></a>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <h3><a href="plugins/springlab/README.md">SpringLab</a></h3>
      <p>Two tube spring reverbs, the Fender Reverb Unit and a blackface amp's, on four spring pans.</p>
    </td>
    <td width="50%" align="center" valign="top">
      <h3><a href="plugins/echolab/README.md">EchoLab</a></h3>
      <p>Three analog echoes: the Boss DM-2, the Deluxe Memory Man with its chorus and vibrato, and the Echoplex EP-3, on tape.</p>
    </td>
  </tr>
</table>

## Download

Install every pedal by hand or with one command, then rescan the plugins in your DAW. To update,
do the same again.

### Windows

**By hand:** download `Windows-Setup.exe` from the [latest release](https://github.com/60cycle/pedallab/releases/latest)
and open it. If Windows says it "protected your PC", click **More info**, then **Run anyway**.

**Or in PowerShell:**

```powershell
irm https://raw.githubusercontent.com/60cycle/pedallab/main/tools/installer/get.ps1 | iex
```

### macOS

**By hand:** download `macOS.pkg` from the [latest release](https://github.com/60cycle/pedallab/releases/latest)
and open it. If macOS blocks it, click **Done**, go to **System Settings → Privacy & Security** and
click **Open Anyway**.

**Or in Terminal:**

```sh
curl -fsSL https://raw.githubusercontent.com/60cycle/pedallab/main/tools/installer/get.sh | sh
```

### Linux

**By hand:** download `Linux.zip` from the [latest release](https://github.com/60cycle/pedallab/releases/latest),
unzip it, copy the `.vst3` folders to `~/.vst3/` or the `.lv2` folders to `~/.lv2/`, and copy the
`art` folder (the pedals' pictures) to `~/.local/share/pedallab/`.

**Or in a terminal:**

```sh
curl -fsSL https://raw.githubusercontent.com/60cycle/pedallab/main/tools/installer/get.sh | sh
```

<details>
<summary>What you need, and uninstalling</summary>
<br>

| System | Needs | Formats | To uninstall |
|---|---|---|---|
| Windows | 10 or 11, 64-bit | VST3 | Remove PedalLab in **Settings → Apps** |
| macOS | 10.15 or later, Apple Silicon or Intel | VST3, Audio Unit | Delete the pedals from `/Library/Audio/Plug-Ins/VST3/` and `/Library/Audio/Plug-Ins/Components/`, and the folder `/Library/Application Support/60 Cycle/PedalLab/` |
| Linux | x86-64, Ubuntu 22.04 or newer | VST3, LV2 | Delete the pedals from `~/.vst3/` and `~/.lv2/`, and the folder `~/.local/share/pedallab/` |

The macOS zip, for installing without the `.pkg`, has an `art` folder too: it goes in
`~/Library/Application Support/60 Cycle/PedalLab/`.

</details>

## How it works

Most pedal plugins copy the *sound* of a pedal with generic filters and clippers. PedalLab
plugins simulate the *circuit*, so each pedal reacts to your playing the way the real one does.

<table>
  <tr>
    <td width="33%" valign="top">
      <h4>The whole circuit</h4>
      Every part of the original schematic, transistors included, worked out sample by sample.
    </td>
    <td width="33%" valign="top">
      <h4>Checked against SPICE</h4>
      Every model is compared with SPICE, the simulator electronics engineers use, and with
      measurements of real pedals where they were published.
    </td>
    <td width="33%" valign="top">
      <h4>Your guitar is part of it</h4>
      Source sets what plays into the pedal: a single coil, a humbucker or a buffer. Roll back
      the guitar's volume and a Fuzz Face cleans up, as the real one does.
    </td>
  </tr>
</table>

A whole circuit takes more CPU than a few filters. On a recent desktop computer that is 1 to 9 % of
one core, from the wahs to the spring reverbs: [CPU use](bench/README.md) shows how much each model needs.

## For developers

Each plugin is a JUCE plugin (C++20) around a shared circuit simulator with no framework
dependencies: a netlist in, samples out, solved with the nodal DK method and non-linear
transistor models.

```
core/           shared by every plugin: the solver, the pickup source, transistor models
plugins/<name>/ one folder per plugin: its models, SPICE references, editor and tools
tools/          repo scripts (ngspice download, licence collection)
docs/           development notes and model research
```

| | |
|---|---|
| [docs/development.md](docs/development.md) | Source layout, editor art, validation tools, adding a model |
| [docs/models.md](docs/models.md) | The research behind every model |
| [bench/README.md](bench/README.md) | The CPU use of every model (tools/bench.py) |
| [TODO.md](TODO.md) | What is next |

### Build from source

```sh
cmake -S . -B build              # fetches JUCE on the first run
cmake --build build -j
build/tools/wahplugintest "build/wahlab/WahLab_artefacts/Release/VST3/WahLab Dev.vst3"   # loads it like a DAW and checks it
cp -r "build/wahlab/WahLab_artefacts/Release/VST3/WahLab Dev.vst3" ~/.vst3/
```

A build from source is a developer's: **WahLab Dev**, with IDs of its own, so it installs beside a
release and a host lists both. Its top bar says DEV and it shares the release's presets; its
version counts as the release it was made from when it looks for a newer one. A project saved
with one opens only with that one.
`-DPEDALLAB_DEV=OFF` builds the release's plugins, as GitHub Actions does. On macOS and Linux those
have their pedal's art outside them ([Editor art](docs/development.md#editor-art)); a developer's have
it inside.

Each plugin's artefacts are in `build/<name>/<Name>_artefacts/Release/` (on macOS also the
Audio Unit, in `AU/`; on Linux also the LV2, in `LV2/`). `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` builds one binary for Apple
Silicon and Intel; `-DPEDALLAB_BUILD_PLUGINS=OFF` builds only the simulator and its command-line
tools, without JUCE. Plugin-specific options are on each plugin's page.

GitHub Actions (`.github/workflows/build.yml`) builds every platform on each push, runs
plugintest on the VST3 and the LV2, pedaltest (the expression pedal's setup), presettest (the
presets and A/B), matchtest (matching DRIVE to the guitar), arttest (finding the pedal's art) and auval on the Audio Unit, and keeps a `PedalLab-<platform>.zip`, with its licences, and the Windows and macOS installers
(`tools/installer/`) as the run's artifacts.

## License

Copyright © 2026 Patrick Demichiel. The code here is free software under the GNU General
Public License, version 3 or later ([LICENSE](LICENSE)). A built plugin also contains JUCE
(AGPLv3), so binaries are distributed as a whole under the GNU Affero General Public License,
version 3 ([LICENSE-AGPL-3.0](LICENSE-AGPL-3.0)). There is no warranty.

Third-party components are listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). If you
pass a binary on, include its `licenses` folder; `tools/collect-licenses.sh <folder>` creates it.

<br>

<p align="center"><sub>Product names are trademarks of their owners, who are not affiliated with PedalLab and do not
endorse it. They are named only to say which pedal's circuit each model was built from.</sub></p>
