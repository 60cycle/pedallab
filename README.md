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
    <td width="33%" align="center" valign="middle">
      <a href="plugins/wahlab/README.md"><img src="docs/images/wahlab.jpg" alt="The WahLab plugin: a black wah pedal with its rocker" width="100%"></a>
    </td>
    <td width="33%" align="center" valign="middle">
      <a href="plugins/fuzzlab/README.md"><img src="docs/images/fuzzlab.jpg" alt="The FuzzLab plugin: a red fuzz pedal" width="100%"></a>
    </td>
    <td width="33%" align="center" valign="middle">
      <a href="plugins/phaselab/README.md"><img src="docs/images/phaselab.jpg" alt="The PhaseLab plugin: a purple phaser pedal with its speed pedal" width="100%"></a>
    </td>
  </tr>
  <tr>
    <td width="33%" align="center" valign="top">
      <h3><a href="plugins/wahlab/README.md">WahLab</a></h3>
      <p>Six classic wahs: Cry Baby, Vox, Colorsound, Maestro Boomerang and Morley Bad Horsie 2, with and without Contour.</p>
    </td>
    <td width="33%" align="center" valign="top">
      <h3><a href="plugins/fuzzlab/README.md">FuzzLab</a></h3>
      <p>Six fuzzes: Fuzz Face (silicon and germanium), Rangemaster, Tone Bender, Big Muff and Octavia.</p>
    </td>
    <td width="33%" align="center" valign="top">
      <h3><a href="plugins/phaselab/README.md">PhaseLab</a></h3>
      <p>The Phase 90 (Script and Block), the Phase 45, the Uni-Vibe, the Small Stone and the Demeter Tremulator.</p>
    </td>
  </tr>
  <tr>
    <td width="33%" align="center" valign="middle">
      <a href="plugins/complab/README.md"><img src="docs/images/complab.jpg" alt="The CompLab plugin: a petrol compressor pedal" width="100%"></a>
    </td>
  </tr>
  <tr>
    <td width="33%" align="center" valign="top">
      <h3><a href="plugins/complab/README.md">CompLab</a></h3>
      <p>Four compressors: the Dyna Comp, the Ross, the Orange Squeezer and the Diamond.</p>
    </td>
  </tr>
</table>

## Download

Get the installer for your system from the [Releases page](https://github.com/60cycle/pedallab/releases)
and run it. It installs every pedal, or the ones you choose, into the folder your DAW scans. A
newer version installs over the old one: the plugin's top bar says when one is out.

| System | Download |
|---|---|
| **Windows** 10/11 (64-bit) | `PedalLab-<version>-Windows-Setup.exe`: VST3 |
| **macOS** 10.15 or later (Apple Silicon and Intel) | `PedalLab-<version>-macOS.pkg`: VST3, and Audio Unit for Logic and GarageBand |
| **Linux** (x86-64, Ubuntu 22.04 or newer) | `PedalLab-<version>-Linux.zip`: VST3, and LV2 for Ardour, Carla, Qtractor |

Then let your DAW or plugin host rescan its plugins. Each plugin's page says how to use it.

<details>
<summary>Windows says "Windows protected your PC"</summary>
<br>

The installer isn't signed yet, so Windows doesn't know it. Click **More info**, then **Run anyway**.
</details>

<details>
<summary>macOS says the installer "can't be opened" or "Apple could not verify" it</summary>
<br>

The installer isn't signed by Apple yet. Click **Done**, then open **System Settings → Privacy &
Security**, scroll down to the message about PedalLab and click **Open Anyway**. Run the installer
again and confirm. The plugins it installs need nothing more.
</details>

<details>
<summary>Linux, or copying the plugins by hand</summary>
<br>

Each system also has a zip with every plugin. Unzip it and copy the plugins you want:

| System | Copy | Into |
|---|---|---|
| Windows | `*.vst3` | `C:\Program Files\Common Files\VST3\` |
| macOS | `*.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| | `*.component` | `~/Library/Audio/Plug-Ins/Components/` |
| Linux | `*.vst3` | `~/.vst3/` |
| | `*.lv2` | `~/.lv2/` |

On macOS a copied plugin is blocked as downloaded: open Terminal and run this for each one
(here WahLab), then restart your DAW.

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/WahLab.vst3 ~/Library/Audio/Plug-Ins/Components/WahLab.component
```
</details>

<details>
<summary>Uninstalling</summary>
<br>

On Windows, remove PedalLab in **Settings → Apps**. On macOS, delete `WahLab.vst3`, `FuzzLab.vst3`,
`PhaseLab.vst3` and `CompLab.vst3` from `/Library/Audio/Plug-Ins/VST3/`, the `.component`s from
`/Library/Audio/Plug-Ins/Components/`, and `/Library/Application Support/60 Cycle/PedalLab`.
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

A whole circuit takes more CPU than a few filters: [CPU use](bench/README.md) shows how much
each model needs.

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
| [docs/models.md](docs/models.md) | The research behind every wah model |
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
`-DPEDALLAB_DEV=OFF` builds the release's plugins, as GitHub Actions does.

Each plugin's artefacts are in `build/<name>/<Name>_artefacts/Release/` (on macOS also the
Audio Unit, in `AU/`; on Linux also the LV2, in `LV2/`). `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` builds one binary for Apple
Silicon and Intel; `-DPEDALLAB_BUILD_PLUGINS=OFF` builds only the simulator and its command-line
tools, without JUCE. Plugin-specific options are on each plugin's page.

GitHub Actions (`.github/workflows/build.yml`) builds every platform on each push, runs
plugintest on the VST3 and the LV2, pedaltest (the expression pedal's setup), presettest (the
presets and A/B), matchtest (matching DRIVE to the guitar) and auval on the Audio Unit, and keeps a `PedalLab-<platform>.zip`, with its licences, and the Windows and macOS installers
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
