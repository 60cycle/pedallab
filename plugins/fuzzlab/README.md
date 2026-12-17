<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/images/fuzzlab-logo-light.svg">
    <img src="../../docs/images/fuzzlab-logo-dark.svg" alt="FuzzLab" width="432">
  </picture>
</h1>

**Six classic fuzz pedals in one plugin, each one rebuilt from its real circuit.**

<img src="../../docs/images/fuzzlab.jpg" alt="The FuzzLab plugin: a red fuzz pedal with knobs for source, drive, guitar volume, model, volume, fuzz and level, a display and a footswitch" width="760">

VST3 for Windows, macOS and Linux · Audio Unit for macOS · LV2 for Linux · Free and open source

[The fuzzes](#the-fuzzes) · [How it works](#how-it-works) · [Download](#download) · [Quick start](#quick-start) · [Controls](#controls) · [For developers](#for-developers)

</div>

## The fuzzes

| In the menu | Based on | What it sounds like | Try it for |
|---|---|---|---|
| **Si Face** | Fuzz Face, silicon | The Fuzz Face with silicon transistors: brighter, more gain and a harder edge than the germanium one. Start here. | Rock leads and riffs that need to cut |
| **Ge Face** | Fuzz Face, germanium (1966-69) | Warmer and rounder. Turn the guitar down and it cleans up almost to clean. | 60s blues-rock, playing the guitar's volume knob |
| **Range 66** | Rangemaster treble booster (1966) | Not a fuzz on its own: one transistor that pushes the treble and the level into an amp that is already breaking up. | A cranked amp, a cutting 60s lead |
| **Bender II** | Tone Bender MkII (1966) | Three transistors: thick, raspy and sustaining, with more gain than a Fuzz Face. | 60s British rock riffs |
| **Muff 77** | Big Muff Pi V3 (about 1977) | Four stages: a smooth, sustaining wall of fuzz, with its TONE on the display. | Long sustained leads, heavy rhythm, doom and stoner |
| **Octavia** | Octavia (Tycobrahe, 1973-76) | A fuzz with an octave up on top: ringing, almost synth-like. | Leads on the neck pickup, above the 12th fret |

All six play at about the same volume, so switching compares the sound, not the level.

<sub>Product names are trademarks of their owners, who are not affiliated with FuzzLab and do
not endorse it. They are named only to say which pedal's circuit each model was built from.</sub>

## How it works

A fuzz pedal is a tiny circuit: one to four transistors and a handful of resistors and
capacitors, wired so that the transistors are driven far past what they can pass cleanly. They
clip your guitar's signal into something close to a square wave. How they clip, and how soft
or sharp the edges are, is the pedal's sound.

Most fuzz plugins copy the *result* with a generic clipper. FuzzLab rebuilds the *pedal*:

1. **The real circuit.** Each model starts from the original pedal's circuit diagram, with
   every part and its value.
2. **Calculated live.** For every sample of your audio, the plugin works out what the
   electricity in that circuit does, transistors included. So it reacts to your playing the
   way the pedal does: pick softly and it sputters, dig in and it saturates.
3. **Checked against SPICE.** Every model is compared with SPICE, the simulator electronics
   engineers use to design circuits, from a whisper (3 mV) to a hot pickup (1 V).

The vintage germanium transistors have no maker's simulation models, so they were built from
measurements: a measured OC44, the gain and leakage of a selected NKT275 pair, an OC75 fitted
to an original unit's voltages. Germanium is also slow, which softens the clipping's edges;
the simulation keeps that too.

Your guitar is part of the circuit. A Fuzz Face draws so much from the pickup that the guitar's
own volume knob changes the sound, not only the level: turn it down and the fuzz cleans up.
FuzzLab has the knob (GUITAR) and the pickup (SOURCE), so that works as it does on the real pedal.

## Download

Download the PedalLab zip for your system from the [Releases page](https://github.com/60cycle/pedallab/releases),
unzip it, and copy FuzzLab into your plugin folder:

| System | Copy | Into |
|---|---|---|
| Windows 10/11 (64-bit) | `FuzzLab.vst3` | `C:\Program Files\Common Files\VST3\` |
| macOS 10.15 or later (Apple Silicon and Intel) | `FuzzLab.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| | `FuzzLab.component` (for Logic, GarageBand) | `~/Library/Audio/Plug-Ins/Components/` |
| Linux (x86-64, Ubuntu 22.04 or newer) | `FuzzLab.vst3` | `~/.vst3/` |
| | `FuzzLab.lv2` (for Ardour, Carla, Qtractor) | `~/.lv2/` |

Then let your DAW or plugin host rescan its plugins.

<details>
<summary>macOS says the plugin "can't be opened", or your DAW doesn't list it</summary>

FuzzLab isn't signed by Apple yet, so macOS blocks a downloaded copy. Open Terminal and run:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/FuzzLab.vst3 ~/Library/Audio/Plug-Ins/Components/FuzzLab.component
```

Then restart your DAW.
</details>

## Quick start

1. **Put FuzzLab first**, straight after your guitar and before the amp, just like a pedal.
   A Fuzz Face especially wants to see the guitar itself.
2. **Set SOURCE** to match what comes in: **SC** for a single-coil guitar, **HB** for
   humbuckers, **BUF** if anything sits before the fuzz (a buffered pedal, a line signal).
3. **Pick a fuzz** by clicking the display, or with the MODEL knob.
4. **Set DRIVE** so your recording hits the pedal as hard as your guitar would.
5. **Play the GUITAR knob**: it is your guitar's volume knob. Turn it down to clean up, up for
   full fuzz. A volume pedal (MIDI) turns it too.

## Controls

| | Control | What it does |
|---|---|---|
| **Input** | SOURCE | What feeds the fuzz: **BUF** (a buffer or line signal), **SC** (single coils) or **HB** (humbuckers). |
| | DRIVE | How hard your recording hits the circuit: at 0 dB a full-scale signal is 1 V, a hot pickup. |
| | GUITAR | The volume knob of a passive guitar, in front of the pedal. Turning it down cleans the fuzz up. With SOURCE on **BUF** the knob is taped over: a buffer stops the cleanup on the real pedal too. |
| **Fuzz** | MODEL | Which of the six fuzzes. |
| | VOLUME | The pedal's volume (Level on the Bender II; Boost on the Range 66, its only knob). |
| | FUZZ | The pedal's gain (Attack on the Bender II, Sustain on the Muff 77, Boost on the Octavia). Taped over on the Range 66. |
| | TONE | *Muff 77 only*, on the display: drag it. |
| **Output** | LEVEL | Output volume, after the pedal. |
| **Footswitch** | FUZZ ON/OFF | The fuzz on or off. |
| **Top bar** | Presets | Factory presets for each model, and your own. The arrows, or the wheel over it, step through them; a click opens the list, with Save, Import and Export. EDITED: changed since it was loaded. A preset leaves SOURCE and DRIVE alone, unless you saved it with the input. |
| | A/B | Two settings to flip between with one click, saved with the project. The copy button puts the one playing into the other. |
| | Blind | Hides which of A and B plays, as X and Y shuffled after every pick, and the pedal with it: pick the one you prefer by ear, then Reveal. |
| **Gear ⚙** | Volume pedal | An expression pedal (MIDI) that is the GUITAR knob: off at the heel, full at the toe. The first time FuzzLab opens it asks whether you have one: rock it, **Done**, or **No pedal**. Or just move it any time: FuzzLab finds it and learns its range by itself. The gear shows it on glass: what it listens to, where it is, its range. **Learn** sets the range exactly, **Invert** swaps heel and toe, and untick **Connected** for this FuzzLab to ignore the pedal, for a pedal meant for another track. Saved with your project. No MIDI from your host? Map the pedal to the *Expression* parameter with its MIDI learn. |
| | Quality | *High* (the default) runs the circuit at 176-192 kHz, the most faithful; *Normal* runs it at 88-96 kHz and uses less CPU. |
| | Guts | The current model's parts, for dialing it in by ear (see Questions). |
| | About | The version, and links: updates, reporting a bug, supporting PedalLab on Ko-fi. When a newer PedalLab is out, a tag beside the gear says so ("9.9.0 OUT"): click it for the settings, with a Download button. |
| | Updates | Opening the gear asks GitHub, once a session, whether a newer PedalLab is out, and shows it with a Download button. Nothing else is sent. |

<details>
<summary><b>Questions</b></summary>

**Which fuzz should I start with?**
Si Face, or Ge Face for the 60s sound. Both clean up when you turn GUITAR down.

**My fuzz sounds harsh and won't clean up.**
SOURCE is probably on BUF. A real Fuzz Face behind a buffer does the same; set SOURCE to your
pickup if the guitar goes straight into FuzzLab.

**What are the Guts?**
The parts builders tune on a real fuzz: each transistor's gain, leakage and speed, and the
resistors they select on test. The panel shows the bias voltages those give, as a builder
measures them, and saves the values with your project. Copy puts them on the clipboard.

**How much CPU does it use?**
More than a wah, as a fuzz runs at High quality by default. Running many copies? Set Quality to
*Normal* in the gear. Every model's figure: [CPU use](../../bench/README.md).

**Does it add latency?**
A tiny amount, which FuzzLab reports to your DAW so it is compensated automatically.
</details>

---

## For developers

FuzzLab is a JUCE plugin (C++20) around a small circuit simulator with no framework
dependencies (`core/`, shared by every PedalLab plugin). Each fuzz model is a netlist, solved
sample by sample with the nodal DK method and non-linear transistor models.

| | |
|---|---|
| [docs/development.md](../../docs/development.md#fuzzlab) | Source layout, the knobs and the guitar's volume, germanium transistors, the Octavia's transformer, the Guts, **adding a fuzz model** |
| [docs/models.md](../../docs/models.md#fuzzlab-fuzz-face-silicon) | The research behind the models |
| [TODO.md](../../TODO.md) | What is next |

### Build from source

The [PedalLab README](../../README.md#build-from-source) builds every plugin. FuzzLab's
artefacts are in `build/fuzzlab/FuzzLab_artefacts/Release/` (`VST3/FuzzLab.vst3`, on macOS
`AU/FuzzLab.component`, on Linux `LV2/FuzzLab.lv2`); `build/tools/fuzzplugintest` loads the VST3
or the LV2 like a DAW and checks it. `-DFUZZLAB_ART=preview` builds with the quick greybox art
(see [Editor art](../../docs/development.md#editor-art)).

```sh
build/tools/fuzztool models                                  # ids and knobs
build/tools/fuzztool render di.wav out.wav single 0.7,1 0.5  # a DI recording, knobs as rotations, guitar volume 5
build/tools/fuzztool loudness                                # every model's level, and its trim
uv run --with numpy --with matplotlib plugins/fuzzlab/reference/compare.py [id ...]
```

### How the models were made

Every model goes through the same four steps; [docs/development.md](../../docs/development.md#fuzzlab)
has the details.

1. **Find the schematic.** From traces of original units and published analyses: Fuzz Central,
   R.G. Keen, ElectroSmash, Kit Rae, Jeorge Tripps. Where sources differ, the SPICE file says
   which value was taken and why.
2. **Simulate it in SPICE.** Each circuit is a SPICE subcircuit (`reference/spice/<id>.lib`),
   its knobs as parameters. Those waveforms are the reference.
3. **Model the transistors.** The silicon parts use their makers' models. The germanium ones
   have none: the OC44 is measured (Holmes et al., DAFx-17), the NKT275 is the OC44 with the
   gain and leakage of a pair selected the way R.G. Keen describes, the OC75 is fitted to an
   original unit's DC voltages. Their slowness is kept: the engine holds each transistor's
   stored charge (`core/spice/transistors.lib` says how each model was made).
4. **Solve it in C++ and compare.** The same netlist runs in the plugin's solver and is
   compared with SPICE (`reference/compare.py`) in the time domain, from 3 mV to 1 V input, at
   each knob's range and with the guitar volume at 10 and 5.

| Menu name | `id` | Source | Transistors | Error vs SPICE |
|---|---|---|---|---|
| Si Face | `fuzzface_si` | Fuzz Central's schematic | BC109C | 1.6 % RMS, harmonics within 0.1 dB |
| Ge Face | `fuzzface_ge` | R.G. Keen, Fuzz Central, Silicon Chip and Dempwolf, who agree on every value | NKT275, from a measured OC44 | 13 % RMS (edge timing), fundamental within 0.3 dB |
| Range 66 | `rangemaster` | R.G. Keen's trace of two originals | OC44, measured | 0.4 % RMS |
| Bender II | `tonebender_mk2` | Fuzz Central, vero-p2p and forum traces of originals (1966 OC75 board) | OC75, fitted to an original | 5.7 % RMS, harmonics within 0.8 dB |
| Muff 77 | `bigmuff` | ElectroSmash, checked against Kit Rae's trace | 2N5088 (for the BC239) | 4.2 % RMS, odd harmonics within 0.1 dB where it clips |
| Octavia | `octavia` | Jeorge Tripps' trace of three originals | silicon, with the reissue's Xicon transformer | 1.9 % RMS, harmonics within 0.2 dB |

Errors are the worst case at 96 kHz (`reference/out/<id>/validation.txt`). They come from the
timing of the clipping edges: the overlaid waveforms differ only where an edge falls between
two samples. Still estimates: the NKT275 and OC75 models (no measured part of either was
found), and the Octavia's transformer, which is unidentified on the original.

## License

FuzzLab is part of [PedalLab](../../README.md) and shares its licence: GPLv3 or later for the
code, AGPLv3 for built plugins (they contain JUCE). See the [PedalLab README](../../README.md#license).
