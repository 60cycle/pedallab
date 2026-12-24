<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/images/reverblab-logo-light.svg">
    <img src="../../docs/images/reverblab-logo-dark.svg" alt="ReverbLab" width="451">
  </picture>
</h1>

**Classic spring reverbs in one plugin: the real circuits, driving a model of the pan's springs.**

<img src="../../docs/images/reverblab.jpg" alt="The ReverbLab plugin: a brown tolex reverb unit with two tubes under a guard, a window on its spring tank, knobs for source, drive, model, tank, dwell, tone, mix and level, a display and two footswitches" width="760">

VST3 for Windows, macOS and Linux · Audio Unit for macOS · LV2 for Linux · Free and open source

[The reverbs](#the-reverbs) · [The pans](#the-pans) · [How it works](#how-it-works) · [Download](#download) · [Quick start](#quick-start) · [Controls](#controls) · [For developers](#for-developers)

</div>

## The reverbs

| In the menu | Based on | What it does | Try it for |
|---|---|---|---|
| **Surf 61** | Fender Reverb Unit 6G15 | The tube unit that goes between guitar and amp. A power tube drives the springs hard through a transformer, so they drip and splash. Dwell, Tone and Mixer. Start here. | Surf, spaghetti western, rockabilly |
| **Black 64** | The reverb of a Fender Princeton Reverb (AA1164) | The reverb built into a blackface amp: gentler on the springs, darker, always a little behind the guitar. One knob. | A clean amp sound with its own reverb, blues, country |

Both play at about the same volume, so switching compares the sound, not the level.

<sub>Product names are trademarks of their owners, who are not affiliated with ReverbLab and do
not endorse it. They are named only to say which unit's circuit each model was built from.</sub>

## The pans

TANK swaps the pan the circuit drives, as you would swap it in the real unit.

| TANK | The pan | Sound |
|---|---|---|
| **2 SHORT** | A small two-spring pan, as measured | Quick, bright flutter, 2.8 s |
| **2 LONG** | The long two-spring pan of the Fender units (type 4) | The classic: slower echoes, 3.4 s |
| **3 SHORT** | A small three-spring pan, as measured | Denser, less flutter, 2.7 s |
| **3 LONG** | The long three-spring pan (type 9) | The smoothest and longest, 3.4 s |

## How it works

In a spring reverb, a small coil shakes one end of a few long springs and a second coil picks up
what arrives at the other end, again and again as the wave runs back and forth. Low notes travel
faster than high ones, so every echo is smeared into a short downward chirp: the drip.

ReverbLab rebuilds both halves:

1. **The real circuit.** Each model starts from the unit's circuit diagram, with every tube and
   part, and works out sample by sample what the electricity does: how hard the driver pushes
   current into the pan's coil, and what the recovery stage makes of the few millivolts that come
   back. The circuits are checked against SPICE, the simulator electronics engineers use.
2. **The springs.** Each spring is a few thousand resonances, placed where the physics of a coiled
   spring puts them, so the chirps, the flutter and the decay come out of the model. The pans'
   delays, brightness and decay are those of real pans, taken from their maker's data and from
   published measurements.
3. **Both ends are real.** The circuit drives the coil's actual resistance and inductance, and the
   springs saturate when they are driven too hard, as real ones do: DWELL and DRIVE change the
   character, not just the amount.

## Download

ReverbLab comes with the PedalLab installer: see [Download](../../README.md#download).

## Quick start

1. **Put ReverbLab where the real unit goes**: straight after the guitar, before the amp.
2. **Set SOURCE** to match what comes in: **SC** for a single-coil guitar, **HB** for
   humbuckers, **BUF** if anything sits before it (another pedal, an amp simulation, a line signal).
3. **Match DRIVE** to your guitar: click IN on the display, pick your pickups and play for a
   few seconds. The springs react to level, so this matters here.
4. **Pick a model** by clicking the display, or with the MODEL knob, and a pan with **TANK**.
5. **Turn DWELL** and watch **PAN** on the display: how hard the springs are driven. Around the
   middle is the pan's rating; above it they start to splash.
6. **Set MIX**, and kick the unit with **CRASH**.

## Controls

| | Control | What it does |
|---|---|---|
| **Input** | SOURCE | What feeds the unit: **BUF** (a buffer or line signal), **SC** (single coils) or **HB** (humbuckers). |
| | DRIVE | How hard your recording hits the circuit: at 0 dB a full-scale signal is 1 V, a hot pickup. Click IN on the display to match it to your guitar. On Black 64, which has no dwell, this is what sets how hard the springs are driven. |
| **Reverb** | MODEL | Which of the reverbs. |
| | TANK | Which pan: two or three springs, short or long. |
| | DWELL | How hard the springs are driven (Surf 61). Taped over on Black 64, which has none. |
| | TONE | The springs' brightness (Surf 61). Taped over on Black 64. |
| | MIX | How much of the springs joins the guitar (Mixer on the tube unit, Reverb on the amp). |
| **Display** | PAN | How hard the pan is driven at this moment, in dB against what its maker rates it for. |
| **Output** | LEVEL | Output volume, after the unit. |
| **Footswitches** | CRASH | Kicks the pan while you hold it down: the springs crash, as when you bump the real unit. |
| | ON/OFF | The reverb on, or a clean bypass. |
| **Top bar** | Presets | Factory presets for each model, and your own. The arrows, or the wheel over it, step through them; a click opens the list, with Save, Import and Export. EDITED: changed since it was loaded. A preset leaves SOURCE and DRIVE alone, unless you saved it with the input. |
| | A/B | Two settings to flip between with one click, saved with the project. The copy button puts the one playing into the other. |
| | Blind | Hides which of A and B plays, as X and Y shuffled after every pick, and the unit with it: pick the one you prefer by ear, then Reveal. |
| **Gear ⚙** | Quality | *Normal* (the default) runs the circuit at 88-96 kHz; *High* at 176-192 kHz, the most faithful, for more CPU. |
| | Match DRIVE | Pick your pickups (Single coil, Humbucker or Buffered: that sets SOURCE) and play for a few seconds: DRIVE is set so your loudest playing hits the circuit as vintage pickups of that kind would. Also from IN on the display. Kept for this computer: every new instance of every lab starts matched. Your projects keep their own DRIVE. |
| | Guts | The current model's parts, for dialing it in by ear (see Questions). |
| | About | The version, and links: updates, reporting a bug, supporting PedalLab on Ko-fi. |

<details>
<summary><b>Questions</b></summary>

**Which reverb should I start with?**
Surf 61 on the 2 LONG pan, DWELL and MIXER around the middle.

**Where does it go: before or after the amp?**
Before, where the real unit sits: guitar, ReverbLab, amp. Black 64 is the reverb from inside an
amp, between its preamp and its power amp; it works in the same place.

**It distorts when I turn DWELL up.**
So does the real one: the driver tube and the springs both run out of room. Watch PAN on the
display, and turn DWELL or DRIVE down.

**What are the Guts?**
The parts that matter most to the sound: the driver transformer's leakage, the capacitor that
keeps bass out of the springs, the one that thins what comes back. The panel shows the bias
voltages they give and saves the values with your project.

**Does it add latency?**
A tiny amount, which ReverbLab reports to your DAW so it is compensated automatically. The tail
rings on for about four seconds after you stop.
</details>

---

## For developers

ReverbLab is a JUCE plugin (C++20) around a small circuit simulator with no framework
dependencies (`core/`, shared by every PedalLab plugin). Each model is a netlist solved sample by
sample with the nodal DK method and non-linear triode and pentode models; the pan is a bank of
resonators between the circuit's two coils.

| | |
|---|---|
| [docs/development.md](../../docs/development.md#reverblab) | Source layout, the tank, validation |
| [docs/models.md](../../docs/models.md#reverblab-fender-reverb-unit-6g15) | The research behind the models and the pans |
| [TODO.md](../../TODO.md) | What is next |

### Build from source

The [PedalLab README](../../README.md#build-from-source) builds every plugin. ReverbLab's
artefacts are in `build/reverblab/ReverbLab_artefacts/Release/`; `build/tools/reverbplugintest`
loads the VST3 or the LV2 like a DAW and checks it. `-DREVERBLAB_ART=preview` builds with the quick
greybox art (see [Editor art](../../docs/development.md#editor-art)).

| Menu name | `id` | Source | Circuit's error vs SPICE |
|---|---|---|---|
| Surf 61 | `reverb6g15` | Fender's schematic and layout of the 6G15, its reissue's service drawing | within 1.3 % RMS, 3.1 % at 5 kHz |
| Black 64 | `princeton` | Fender's schematic and layout of the AA1164, read against the AB763 drawings | within 0.3 % RMS, 2.6 % far into clipping |

The pans are checked against published impulse responses of real pans (the two short ones); the
long ones use their maker's data. None is checked against a recording of a real unit yet.
