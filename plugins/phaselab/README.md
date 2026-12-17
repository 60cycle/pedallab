<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/images/phaselab-logo-light.svg">
    <img src="../../docs/images/phaselab-logo-dark.svg" alt="PhaseLab" width="500">
  </picture>
</h1>

**Four classic phasers and an optical tremolo in one plugin, each one rebuilt from its real circuit, its LFO included.**

<img src="../../docs/images/phaselab.jpg" alt="The PhaseLab plugin: a purple phaser pedal with knobs for source, drive, model, speed, depth and level, a mode switch, a display and a footswitch, and an expression pedal beside it for the speed" width="760">

VST3 for Windows, macOS and Linux · Audio Unit for macOS · LV2 for Linux · Free and open source

[The phasers](#the-phasers) · [How it works](#how-it-works) · [Download](#download) · [Quick start](#quick-start) · [Controls](#controls) · [For developers](#for-developers)

</div>

## The phasers

| In the menu | Based on | What it sounds like | Try it for |
|---|---|---|---|
| **Phase 90** | MXR Phase 90: Script (1974) and Block logo | The classic four-stage swirl. **SCRIPT** is the warm, subtle original; **BLOCK** adds the later version's feedback, for a more resonant, vocal sweep. Start here. | Funk rhythm, slow sweeps on a crunchy rhythm part, 70s rock leads |
| **Phase 45** | MXR Phase 45 (1976) | Two stages, one notch: a gentler, cleaner sweep that stays in the background. | Clean arpeggios, movement that doesn't take over a mix |
| **Uni-Vibe** | Shin-ei Uni-Vibe (1968) | A lamp and four light cells sweep four uneven stages: a throbbing, lopsided swirl. **CHORUS** mixes in the dry signal, **VIBRATO** wobbles the pitch. | Psychedelic leads, slow Chorus on clean chords |
| **Small Stone** | Electro-Harmonix Small Stone, Issue J | A smooth, deep sweep that glides evenly from low to high. **COLOR** peaks the sound between the notches and widens the sweep, for a jet-like whoosh. | Synth-like pads, fast warble at high Speed |
| **Tremulator** | Demeter TRM-1 Tremulator | Not a phaser: an optical tremolo. The level dips as an LED lights a light cell, soft at slow speeds, choppy when fast. | Surf and clean chords, a rhythmic pulse |

All five play at about the same volume, so switching compares the sound, not the level.

<sub>Product names are trademarks of their owners, who are not affiliated with PhaseLab and do
not endorse it. They are named only to say which pedal's circuit each model was built from.</sub>

## How it works

A phaser splits your signal in two. One half goes through a chain of stages that each delay
some frequencies more than others (they shift their *phase*); mixed back with the dry half,
those frequencies cancel, and the sound gets *notches*. A second small circuit, the LFO, slowly
moves the stages, so the notches sweep up and down: that is the swirl.

Most phaser plugins copy the *result* with generic filters and a clean triangle or sine. PhaseLab
rebuilds the *pedal*:

1. **The real circuit.** Each model starts from the original pedal's circuit diagram, with
   every part and its value, the audio path and the LFO.
2. **Calculated live.** For every sample of your audio, the plugin works out what the
   electricity in both circuits does, transistors and JFETs included. The sweep has the shape
   the real oscillator gives it, and on the Uni-Vibe and the Tremulator the lag of their light
   cells (and of the Uni-Vibe's lamp, warming up and cooling down).
3. **Checked against SPICE.** Every model is compared with SPICE, the simulator electronics
   engineers use to design circuits: the notches, the waveforms and the LFO's rate and swing.
   The Uni-Vibe's light cells are fitted to measurements of an original unit.

That is also why there is no tempo sync: the speed comes from the circuit, as on the real pedal.
And bypassed, the LFO keeps running, as the real pedal's does.

## Download

Download the PedalLab zip for your system from the [Releases page](https://github.com/60cycle/pedallab/releases),
unzip it, and copy PhaseLab into your plugin folder:

| System | Copy | Into |
|---|---|---|
| Windows 10/11 (64-bit) | `PhaseLab.vst3` | `C:\Program Files\Common Files\VST3\` |
| macOS 10.15 or later (Apple Silicon and Intel) | `PhaseLab.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| | `PhaseLab.component` (for Logic, GarageBand) | `~/Library/Audio/Plug-Ins/Components/` |
| Linux (x86-64, Ubuntu 22.04 or newer) | `PhaseLab.vst3` | `~/.vst3/` |
| | `PhaseLab.lv2` (for Ardour, Carla, Qtractor) | `~/.lv2/` |

Then let your DAW or plugin host rescan its plugins.

<details>
<summary>macOS says the plugin "can't be opened", or your DAW doesn't list it</summary>

PhaseLab isn't signed by Apple yet, so macOS blocks a downloaded copy. Open Terminal and run:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/PhaseLab.vst3 ~/Library/Audio/Plug-Ins/Components/PhaseLab.component
```

Then restart your DAW.
</details>

## Quick start

1. **Put PhaseLab where a phaser goes**: after your guitar, before the amp, and after any
   drive or fuzz.
2. **Set SOURCE** to match what comes in: **SC** for a single-coil guitar, **HB** for
   humbuckers, **BUF** if anything sits before it (another pedal, a line signal).
3. **Pick a model** by clicking the display, or with the MODEL knob.
4. **Set SPEED**, and on the Uni-Vibe and the Tremulator, **DEPTH**. The display's SWEEP row
   shows where the sweep is and its rate in Hz.
5. **Flip MODE** on the models that have a switch: the names beside it change with the model.

## Controls

| | Control | What it does |
|---|---|---|
| **Input** | SOURCE | What feeds the pedal: **BUF** (a buffer or line signal), **SC** (single coils) or **HB** (humbuckers). |
| | DRIVE | How hard your recording hits the circuit: at 0 dB a full-scale signal is 1 V, a hot pickup. |
| **Phase** | MODEL | Which of the five pedals. |
| | MODE | The model's switch: **SCRIPT** / **BLOCK** on the Phase 90, **CHORUS** / **VIBRATO** on the Uni-Vibe, **NORMAL** / **COLOR** on the Small Stone. Taped over on the Phase 45 and the Tremulator, which have none. |
| | SPEED | How fast it sweeps (the Small Stone's Rate). The speed pedal turns it. |
| | DEPTH | The Uni-Vibe's Intensity (how much of its LFO swings the lamp) and the Tremulator's Depth (how far the level dips). Taped over on the Phase 90, the Phase 45 and the Small Stone, which have none. |
| **Output** | LEVEL | Output volume, after the pedal. |
| **Footswitch** | PHASE ON/OFF | The effect on or off. Bypassed, the LFO keeps running. |
| **Top bar** | Presets | Factory presets for each model, and your own. The arrows, or the wheel over it, step through them; a click opens the list, with Save, Import and Export. EDITED: changed since it was loaded. A preset leaves SOURCE and DRIVE alone, unless you saved it with the input. |
| | A/B | Two settings to flip between with one click, saved with the project. The copy button puts the one playing into the other. |
| | Blind | Hides which of A and B plays, as X and Y shuffled after every pick, and the pedal with it: pick the one you prefer by ear, then Reveal. |
| **Gear ⚙** | Speed pedal | An expression pedal (MIDI) that is the SPEED knob, as the Uni-Vibe's own pedal sets its speed: slow at the heel, full at the toe. Rock it and the knob turns; turn the knob and the pedal on the floor beside PhaseLab rocks with it. Drag that pedal, or scroll over it, to move it with the mouse. The first time PhaseLab opens it asks whether you have one: rock it, **Done**, or **No pedal**. Or just move yours any time: PhaseLab finds it and learns its range by itself. The gear shows it on glass: what it listens to, where it is, its range. **Learn** sets the range exactly, **Invert** swaps heel and toe, and untick **Connected** for this PhaseLab to ignore the pedal, for a pedal meant for another track. Saved with your project. No MIDI from your host? Map the pedal to the *Expression* parameter with its MIDI learn. |
| | Quality | *Normal* (the default) runs the circuit at 88-96 kHz; *High* at 176-192 kHz, the most faithful, for more CPU. |
| | Guts | The current model's parts, for dialing it in by ear (see Questions). |
| | About | The version, and links: updates, reporting a bug, supporting PedalLab on Ko-fi. When a newer PedalLab is out, a tag beside the gear says so ("9.9.0 OUT"): click it for the settings, with a Download button. |
| | Updates | Opening the gear asks GitHub, once a session, whether a newer PedalLab is out, and shows it with a Download button. Nothing else is sent. |

<details>
<summary><b>Questions</b></summary>

**Which phaser should I start with?**
Phase 90 on SCRIPT. It's the sound most people mean when they say "phaser".

**Can it sync to my DAW's tempo?**
No. The speed is the circuit's own, and its sweep is not a clean triangle, as on the real pedal.

**What are the Guts?**
The parts builders tune on a real phaser: the trimmer that sets where the sweep sits, the
JFETs, and per model the Uni-Vibe's lamp and light cells, the Small Stone's chips and sweep
range, the Tremulator's LED and light cell, and the LFOs' timing. The panel shows the bias
voltages they give and saves the values with your project.

**How much CPU does it use?**
The Tremulator and the Phase 45 little; the Uni-Vibe and the Small Stone the most, about ten
times as much. A mono guitar on a stereo track runs one channel. Every model's figure:
[CPU use](../../bench/README.md).

**Does it add latency?**
A tiny amount, which PhaseLab reports to your DAW so it is compensated automatically.
</details>

---

## For developers

PhaseLab is a JUCE plugin (C++20) around a small circuit simulator with no framework
dependencies (`core/`, shared by every PedalLab plugin). Each model is two netlists, the audio
path and its LFO, solved sample by sample with the nodal DK method and non-linear transistor,
JFET, op-amp and OTA models.

| | |
|---|---|
| [docs/development.md](../../docs/development.md#phaselab) | Source layout, how the LFO sweeps the audio path, lamps and light cells, OTAs, the solver's changes, validation |
| [docs/models.md](../../docs/models.md#phaselab-phase-90) | The research behind every model: sources, fits, open points |
| [TODO.md](../../TODO.md) | What is next |

### Build from source

The [PedalLab README](../../README.md#build-from-source) builds every plugin. PhaseLab's
artefacts are in `build/phaselab/PhaseLab_artefacts/Release/` (`VST3/PhaseLab.vst3`, on macOS
`AU/PhaseLab.component`, on Linux `LV2/PhaseLab.lv2`); `build/tools/phaseplugintest` loads the
VST3 or the LV2 like a DAW and checks it. `-DPHASELAB_ART=preview` builds with the quick greybox
art (see [Editor art](../../docs/development.md#editor-art)).

```sh
build/tools/phasetool models                                  # ids, knobs, Mode names
build/tools/phasetool lfo 96000 0.5 20 lfo.csv                # the LFO alone: rate and swing
build/tools/phasetool render di.wav out.wav single 0.5,1 0    # a DI recording, Speed and Depth, Mode up
build/tools/phasetool loudness                                # every model's level, and its trim
uv run --with numpy --with matplotlib plugins/phaselab/reference/compare.py [id ...]
```

### How the models were made

Every model goes through the same four steps; [docs/models.md](../../docs/models.md#phaselab-phase-90)
has the details for each.

1. **Find the schematic.** General Guitar Gadgets' traces for the Phase 90, the Phase 45 and
   the Small Stone; R.G. Keen's NeoVibe, checked against an original's drawing (Darabundit et
   al., DAFx-19), for the Uni-Vibe; Tasa's drawing, as verified layouts publish it, for the
   Tremulator.
2. **Simulate it in SPICE.** Each audio path and each LFO is a SPICE subcircuit
   (`reference/spice/`), with the lamp, light cells and OTA bias where the model has them.
   Those are the reference.
3. **Fit what the drawing doesn't say.** The JFETs take the middle of their data sheets'
   ranges, and each trimmer is set so the sweep sits where builders set it. The Uni-Vibe's
   lamp and light cells are fitted to DAFx-19's measurements of an original, the Tremulator's
   vactrol to its data sheet.
4. **Solve it in C++ and compare.** The same netlists run in the plugin's solver and are
   compared with SPICE (`reference/compare.py`): the response with the sweep held at several
   points, the waveforms, and the LFO's rate and swing.

| Menu name | `id` | Sweep | Speed range | Error vs SPICE (time domain) |
|---|---|---|---|---|
| Phase 90 | `phase90` | notches 70–900 Hz and 420 Hz–5.2 kHz | 0.13–10 Hz | 0.6 % RMS, notches within 1 % |
| Phase 45 | `phase45` | one notch, 170 Hz–2.75 kHz | 0.14–7.9 Hz | 0.2 % RMS, notch within 2 % |
| Uni-Vibe | `univibe` | four uneven notches, about 250 Hz–6 kHz | 0.86–7.9 Hz | 0.11 % RMS, response within 0.11 dB |
| Small Stone | `smallstone` | notches 140 Hz–1.05 kHz and 800 Hz–6 kHz (COLOR: 95 Hz–1.6 kHz and 550 Hz–9 kHz) | 0.14–20 Hz (COLOR about 0.7×) | 0.46 % RMS, response within 0.2 dB to 2 kHz |
| Tremulator | `tremulator` | the level dips 8 dB at Depth 7, 18 dB at 10 | 0.96–20 Hz | 0.01 % RMS, response within 0.001 dB |

Measured at 96 kHz (`reference/out/<id>/validation.txt`); every LFO's rate is within 0.13 % of
SPICE. Above 5 kHz the engine's notches sit slightly low, from the trapezoidal rule's frequency
warping, which High quality reduces. Still estimates: the JFETs (no measured 2N5952 was found),
and the Uni-Vibe's light-cell fit, which stands on one unit's measurements. No model is yet
checked against recordings of a real pedal.

## License

PhaseLab is part of [PedalLab](../../README.md) and shares its licence: GPLv3 or later for the
code, AGPLv3 for built plugins (they contain JUCE). See the [PedalLab README](../../README.md#license).
