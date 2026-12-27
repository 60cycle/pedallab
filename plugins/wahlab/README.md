<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/images/wahlab-logo-light.svg">
    <img src="../../docs/images/wahlab-logo-dark.svg" alt="WahLab" width="420">
  </picture>
</h1>

**Six classic wah pedals in one plugin, each one rebuilt from its real circuit.**

<img src="../../docs/images/wahlab.jpg" alt="The WahLab plugin: a wah pedal with knobs for input, wah, output and auto-wah, a display, two footswitches and the rocker pedal" width="760">

VST3 for Windows, macOS and Linux · Audio Unit for macOS · LV2 for Linux · Free and open source

[The wahs](#the-wahs) · [How it works](#how-it-works) · [Download](#download) · [Quick start](#quick-start) · [Controls](#controls) · [For developers](#for-developers)

</div>

## Hear it

<!-- DEMO VIDEO: replace the line below once the video exists.
     Easiest: edit this file on github.com and drag the .mp4 (under 100 MB) into the editor;
     GitHub uploads it and inserts a link that plays right here on the page.
     Or a YouTube thumbnail that links to the video:
     [![WahLab demo](https://img.youtube.com/vi/VIDEO_ID/maxresdefault.jpg)](https://www.youtube.com/watch?v=VIDEO_ID) -->

> 🎬 **Demo video coming soon:** all six wahs on the same riff, then each one in the style it suits best.

## The wahs

| In the menu | Based on | What it sounds like | Try it for |
|---|---|---|---|
| **Classic 95** | Dunlop Cry Baby GCB-95 | The classic wah. A bright, cutting toe that sits on top of a loud mix. Start here. | Rock and metal solos, funk rhythm |
| **Brit 67** | Vox V847 | Close to Classic 95, but smoother and softer. Vintage rather than aggressive. | 60s blues-rock, slow vocal sweeps |
| **Color 70** | Colorsound wah | Reaches the lowest of all, with a strong, sharp peak. Thick and vocal. | Fuzz leads, the pedal parked halfway for a nasal lead tone |
| **Boomer** | Maestro Boomerang | A short sweep with the most resonant heel. It says "yow" more than "wah". | Talking-wah phrases, a doom or stoner growl |
| **Wild Horso** | Morley Bad Horsie 2 | A wide, smooth, gentle sweep that never gets harsh, even with lots of gain. | High-gain and shred leads |
| **Wild Horso Contour** | Morley Bad Horsie 2, Contour mode | The same wah, plus a second peak you place with the CONTOUR knob. | A more vocal, two-voiced lead |

All six play at about the same volume, so switching compares the sound, not the level.

<sub>Product names are trademarks of their owners, who are not affiliated with WahLab and do
not endorse it. They are named only to say which pedal's circuit each model was built from.</sub>

## How it works

A wah pedal is a small circuit: a coil, a few capacitors and resistors, and one or two
transistors. Rocking the pedal turns a knob inside it, and that slides a narrow boost (a
*resonant peak*) up and down the frequencies of your guitar. That moving peak is the "wah".

Most wah plugins copy the *result* with a generic filter. WahLab rebuilds the *pedal*:

1. **The real circuit.** Each model starts from the original pedal's circuit diagram, with
   every part and its value.
2. **Calculated live.** For every sample of your audio, the plugin works out what the
   electricity in that circuit does, transistors included. So it reacts to your playing the
   way the pedal does: dig in and it starts to grit, play softly and it stays clean.
3. **Checked twice.** Every model is compared with SPICE, the simulator electronics engineers
   use to design circuits, and matches it within a decibel. Where measurements of the real
   pedals were published, the models are matched to those as well.

That is also why the six wahs differ the way the pedals do: each has its own parts, so each
has its own sweep, sharpness and growl. Even the way your pickup and the pedal affect each
other is part of it (the SOURCE switch).

## Download

WahLab comes with the PedalLab installer: see [Download](../../README.md#download).

## Quick start

1. **Put WahLab first**, straight after your guitar and before the amp, just like a pedal.
2. **Set SOURCE** to match what comes in: **SC** for a single-coil guitar, **HB** for
   humbuckers, **BUF** if anything sits before the wah (a compressor, a fuzz, a buffered pedal).
3. **Match DRIVE** to your guitar: click IN on the display, pick your pickups and play for a
   few seconds, your loudest parts too. DRIVE is set so your guitar hits the circuit as vintage
   pickups of that kind would, and every new WahLab on this computer starts there.
4. **Pick a wah** by clicking the display, or with the MODEL knob.
5. **Rock it**, one of three ways:
   - **An expression pedal** (MIDI): the first time WahLab opens, it asks whether you have one:
     rock it and click **Done**, or **No pedal**. Or just move it any time: WahLab finds it and
     learns its range by itself.
   - **In your DAW:** drag the pedal on screen, or automate the *Pedal* parameter.
   - **Hands free:** set AUTO to **ENV** (the wah follows how hard you pick) or **LFO** (it sweeps on its own).

## Controls

| | Control | What it does |
|---|---|---|
| **Input** | SOURCE | What feeds the wah: **BUF** (a buffer or line signal), **SC** (single coils) or **HB** (humbuckers). A vintage wah changes how a pickup sounds; this reproduces that. |
| | DRIVE | How hard your signal hits the circuit. Turn it up for more grit; the volume stays the same. Click IN on the display to match it to your guitar. |
| **Wah** | MODEL | Which of the six wahs. |
| | RESPONSE | How the sweep follows your foot: **ORIG** (the real pedal's feel), **EVEN** (the pitch moves evenly), **LIN** (no taper), **HEEL** (more of the sweep near the heel) or **TOE** (more near the toe). |
| | Q | How sharp and vocal the peak is. Centre is the original pedal. |
| | RANGE | Moves the whole sweep lower or higher, up to an octave. Centre is the original pedal. |
| | CONTOUR | *Wild Horso Contour only:* where the second peak sits. |
| **Output** | LEVEL | Output volume. |
| | BOOST | How much louder the BOOST footswitch makes it, for solos. |
| **Auto** | MODE | **OFF**, **ENV** (follows your picking) or **LFO** (sweeps by itself). |
| | SENS, ATTACK, RELEASE | ENV: how easily it opens, and how fast it opens and closes. |
| | RATE | LFO: how fast it sweeps. |
| | DEPTH | How far it moves: up from the heel, or down from the toe when turned left. |
| **Footswitches** | WAH ON/OFF, BOOST | The wah on or off (smoothly, no click), and the solo boost. |
| **Top bar** | Presets | Factory presets for each model, and your own. The arrows, or the wheel over it, step through them; a click opens the list, with Save, Import and Export. EDITED: changed since it was loaded. A preset leaves SOURCE and DRIVE alone, unless you saved it with the input. |
| | A/B | Two settings to flip between with one click, saved with the project. The copy button puts the one playing into the other. |
| | Blind | Hides which of A and B plays, as X and Y shuffled after every pick, and the pedal with it: pick the one you prefer by ear, then Reveal. |
| **Gear ⚙** | Expression pedal | Usually nothing to do. **Learn** sets the pedal's range exactly, **Invert** swaps heel and toe. Untick **Connected** and this WahLab ignores the pedal, for a pedal meant for another track. Saved with your project. |
| | Quality | *Normal* (the default) runs the circuit at 88-96 kHz; *High* at 176-192 kHz, the most faithful, for more CPU. |
| | Match DRIVE | Pick your pickups (Single coil, Humbucker or Buffered: that sets SOURCE) and play for a few seconds: DRIVE is set so your loudest playing hits the circuit as vintage pickups of that kind would, about 0.45 V for a single coil, 0.85 V for a humbucker, 0.63 V buffered. Also from IN on the display. Kept for this computer: every new instance of every lab starts matched, and switching SOURCE moves DRIVE with it. Your projects keep their own DRIVE. Clips? Turn your interface's input gain down and match again. |
| | About | The version, and links: updates, reporting a bug, supporting PedalLab on Ko-fi. When a newer PedalLab is out, a tag beside the gear says so ("9.9.0 OUT"): click it for the settings, with a Download button. |
| | Updates | Opening the gear asks GitHub, once a session, whether a newer PedalLab is out, and shows it with a Download button. Nothing else is sent. |

<details>
<summary><b>Questions</b></summary>

**Which wah should I start with?**
Classic 95. It's the sound most people mean when they say "wah".

**Do I need an expression pedal?**
No. Drag the pedal on screen, automate it in your DAW, or let AUTO move it.

**How much CPU does it use?**
Little, for a full circuit simulation. The two Wild Horso models use about one and a half times as
much as the others, and *High* quality about doubles it. Every model's figure:
[CPU use](../../bench/README.md).

**Does it add latency?**
A tiny amount, which WahLab reports to your DAW so it is compensated automatically.

**Can it squeal?**
Only the Boomer could, with Q all the way up and RANGE turned down, so its knobs stop just before
that point.
</details>

---

## For developers

WahLab is a JUCE plugin (C++20) around a small circuit simulator with no framework
dependencies (`core/`, shared by every PedalLab plugin). Each wah model is a netlist, solved
sample by sample with the nodal DK method and non-linear transistor models.

| | |
|---|---|
| [docs/development.md](../../docs/development.md) | Source layout, editor art, what each control does inside the circuit, validation tools, **adding a wah model** |
| [docs/models.md](../../docs/models.md) | The research behind every model: sources, fixes, measurements, open points |
| [TODO.md](../../TODO.md) | What is next |

### Build from source

The [PedalLab README](../../README.md#build-from-source) builds every plugin. WahLab's artefacts
are in `build/wahlab/WahLab_artefacts/Release/` (`VST3/WahLab.vst3`, on macOS
`AU/WahLab.component`, on Linux `LV2/WahLab.lv2`). `-DWAHLAB_ART=preview` builds with the quick
greybox art (see [Editor art](../../docs/development.md#editor-art)).

### How the models were made

Every model goes through the same four steps; [docs/models.md](../../docs/models.md) has the details for each.

1. **Find the schematic.** The Cry Baby from a published LTspice model, cross-checked part by
   part against three independent netlists; the Vox, Colorsound and Maestro from the guitarix
   project's schematics; the Morley transcribed from Morley's own engineering print, twice and
   independently, until the two netlists matched.
2. **Simulate it in SPICE.** Each circuit is a SPICE subcircuit (`reference/spice/<id>.lib`),
   swept across the whole pot travel with ngspice. Those curves are the reference.
3. **Match the real pedals.** A schematic is not a pedal: what matters most is often not on
   the diagram. The biggest is the coil's loss, which sets how sharp the heel is; without it
   the heel is two to three times too sharp. It was fitted to CCRMA's measurement of a real
   GCB-95 and to LCR-meter readings of real wah inductors, then confirmed on a measured Vox
   V847. The Vox and Colorsound are fixed to bench measurements of real units, and each
   pedal's taper and travel are fitted to the measured heel and toe.
4. **Solve it in C++ and compare.** The same netlist runs in the plugin's solver and is
   compared with SPICE (`reference/compare.py`), in frequency and in time, at up to 2 V input.

| Menu name | `id` | Source | Sweep | Q (toe..heel) | Error vs SPICE |
|---|---|---|---|---|---|
| Classic 95 | `gcb95` | Cushychicken LTspice, fitted to CCRMA's measurement | 470 Hz – 2.16 kHz | 2.7 – 8.1 | ≤ 0.4 dB |
| Brit 67 | `v847` | guitarix, fixed to a measured V847 | 488 Hz – 2.2 kHz | 2.7 – 8.0 | ≤ 0.4 dB |
| Color 70 | `colorsound` | guitarix, fixed to measured Sola Sound wahs | 323 Hz – 2.08 kHz | 4.0 – 14 | ≤ 0.4 dB |
| Boomer | `boomerang` | guitarix, estimated inductor losses | 408 Hz – 1.34 kHz | 3.6 – 18 | ≤ 0.4 dB |
| Wild Horso | `badhorsie2` | Morley print, transcribed | 372 Hz – 1.85 kHz | 2.5 – 4.5 | ≤ 0.4 dB |
| Wild Horso Contour | `badhorsie2contour` | Morley print, transcribed | the same, plus a second peak at 470 Hz – 3.3 kHz | 0.7 – 5.0 | 0.64 dB |

Errors are for a line source at 96 kHz (`reference/out/<id>/validation.txt`). In time, every
model is within 1.5 % RMS of SPICE at up to 2 V input, harmonics within about 0.5 dB. Still
estimates: the coil losses of the Boomerang and the Bad Horsie 2 (no measurement of either
pedal was found), and the Bad Horsie 2's light-dependent resistor, whose range the print
does not give.

## License

WahLab is part of [PedalLab](../../README.md) and shares its licence: GPLv3 or later for the
code, AGPLv3 for built plugins (they contain JUCE). See the [PedalLab README](../../README.md#license).
