<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/images/echolab-logo-light.svg">
    <img src="../../docs/images/echolab-logo-dark.svg" alt="EchoLab" width="374">
  </picture>
</h1>

**Classic analog echoes in one plugin: the real circuits, round a model of the chip or the tape that delays the sound.**

<img src="../../docs/images/echolab.jpg" alt="The EchoLab plugin: a wide silver echo pedal with a window on eight amber lamps, knobs for source, drive, model, gain, time, repeats, mix, depth, mode and level, a display and a footswitch" width="760">

VST3 for Windows, macOS and Linux · Audio Unit for macOS · LV2 for Linux · Free and open source

[The echoes](#the-echoes) · [How it works](#how-it-works) · [Download](#download) · [Quick start](#quick-start) · [Controls](#controls) · [For developers](#for-developers)

</div>

## The echoes

| In the menu | Based on | What it does | Try it for |
|---|---|---|---|
| **Dark 81** | Boss DM-2 | One delay chip, 20 to 300 ms. Every repeat is darker and softer than the last, so they sit behind the guitar and never in its way. Start here. | Slapback, thickening a lead, country, dub |
| **Warble 78** | Electro-Harmonix Deluxe Memory Man | Two delay chips, up to half a second, clearer repeats, and an LFO that sways them: slow for a chorus, fast for a vibrato. Its input gain colours the dry sound too. | Long ambient echoes, swells, chorus without a chorus pedal |
| **Tape 70** | Maestro Echoplex EP-3 | A loop of tape between two heads, 60 to 600 ms. The clearest repeats of the three: they soften as they get loud and waver as the tape runs. Its preamp brightens the guitar even with no echo. | Rockabilly slapback, leads, runaway swells, the preamp alone |

All three play at about the same volume, so switching compares the sound, not the level.

<sub>Product names are trademarks of their owners, who are not affiliated with EchoLab and do
not endorse it. They are named only to say which unit's circuit each model was built from.</sub>

## How it works

An analog echo has no memory in the computer's sense. In the two pedals a delay chip holds the
sound: a row of 4096 tiny capacitors that hand it on from one to the next at every tick of a clock,
like a line of people passing buckets: a bucket brigade. A slower clock makes a longer delay and a
duller sound. The Echoplex records on a loop of tape and plays it back a few inches further on:
the further apart the two heads, the longer the delay.

EchoLab rebuilds the whole unit:

1. **The real circuit.** Each model starts from the pedal's circuit diagram, with every
   transistor, op-amp and part, and works out sample by sample what the electricity does. The
   circuits are checked against SPICE, the simulator electronics engineers use.
2. **The chip.** It samples the sound at the pedal's own clock, not your DAW's: slow clocks dull
   the repeats, turning TIME bends their pitch, and the chip distorts when it runs out of room,
   all as in its maker's data sheet.
3. **The tape.** Every moment of sound lies at its own place on the tape. The tape softens what is
   recorded too loud, loses the shortest waves at the play head, by the head maker's figures, and
   runs a little unevenly. Slide the heads with TIME and what is under way bends in pitch.
4. **What goes round.** A delay chip is noisy, so the pedals squeeze the sound on its way in and
   stretch it on its way out. Each repeat goes through that, and through the filters, again. That
   is why they get darker and softer, and why an echo takes off by itself when REPEATS is far up.

The eight lamps are the next eight repeats: a note runs along them at the speed TIME sets, each as
bright as that repeat is loud.

## Download

EchoLab comes with the PedalLab installer: see [Download](../../README.md#download).

## Quick start

1. **Put EchoLab after your drive pedals**, before the amp, or after the amp simulation.
2. **Set SOURCE** to match what comes in: **SC** for a single-coil guitar, **HB** for
   humbuckers, **BUF** if anything sits before it (another pedal, an amp simulation, a line signal).
3. **Match DRIVE** to your guitar: click IN on the display, pick your pickups and play for a
   few seconds.
4. **Pick a model** by clicking the display, or with the MODEL knob.
5. **Turn TIME**: the display shows the delay in milliseconds. Then set **REPEATS** and **MIX**.
6. On **Warble 78**, turn **DEPTH** up and flip **MODE** between chorus and vibrato. On **Tape 70**,
   DEPTH is how unevenly the tape runs.

## Controls

| | Control | What it does |
|---|---|---|
| **Input** | SOURCE | What feeds the pedal: **BUF** (a buffer or line signal), **SC** (single coils) or **HB** (humbuckers). |
| | DRIVE | How hard your recording hits the circuit: at 0 dB a full-scale signal is 1 V, a hot pickup. Click IN on the display to match it to your guitar. |
| **Echo** | MODEL | Which of the echoes. |
| | GAIN | On Warble 78 the pedal's own input gain (Level), dry sound included. On Tape 70 how loud the tape is recorded: 5 is as Maestro's manual sets it, further up the repeats get louder, then softer in their attack. Taped over on Dark 81, which has none. |
| | TIME | The delay, longest at 10. (The DM-2's own Repeat Rate knob turns the other way.) Turned while a repeat is out, it bends its pitch. |
| | REPEATS | How much of each repeat goes round again. From about 7 on Dark 81 and 8 on Warble 78 and Tape 70 they grow instead of fading. |
| | MIX | How loud the repeats are. On Dark 81 the dry sound stays as it is; on the other two it is a blend, from dry alone to repeats alone. |
| | DEPTH | How far the delay sways (Warble 78), or how unevenly the tape runs (Tape 70): none at 0, as much as Maestro allows at 5, a worn machine at 10. |
| | MODE | How fast: **CHORUS**, about once a second, or **VIBRATO**, four times (Warble 78). |
| **Lamps** | | The next eight repeats, each as bright as it is loud. |
| **Display** | TIME | The delay in milliseconds; the dot moves as it sways, or as the heads slide. |
| **Output** | LEVEL | Output volume, after the pedal. |
| **Footswitch** | ON/OFF | The echo on, or a clean bypass. |
| **Top bar** | Presets | Factory presets for each model, and your own. The arrows, or the wheel over it, step through them; a click opens the list, with Save, Import and Export. EDITED: changed since it was loaded. A preset leaves SOURCE and DRIVE alone, unless you saved it with the input. |
| | A/B | Two settings to flip between with one click, saved with the project. The copy button puts the one playing into the other. |
| | Blind | Hides which of A and B plays, as X and Y shuffled after every pick, and the pedal with it: pick the one you prefer by ear, then Reveal. |
| **Gear ⚙** | Quality | *Normal* (the default) runs the circuit at 88-96 kHz; *High* at 176-192 kHz, the most faithful, for more CPU. |
| | Match DRIVE | Pick your pickups (Single coil, Humbucker or Buffered: that sets SOURCE) and play for a few seconds: DRIVE is set so your loudest playing hits the circuit as vintage pickups of that kind would. Also from IN on the display. Kept for this computer: every new instance of every lab starts matched. Your projects keep their own DRIVE. |
| | Guts | The current model's parts, for dialing it in by ear (see Questions). |
| | About | The version, and links: updates, reporting a bug, supporting PedalLab on Ko-fi. |

<details>
<summary><b>Questions</b></summary>

**Which echo should I start with?**
Dark 81, with TIME and MIX around the middle and REPEATS at 4.

**It keeps getting louder and does not stop.**
REPEATS is past the point where each repeat comes back louder than the last. The real units do
that too, and players use it: ride REPEATS to hold it, or turn it down to end it.

**Can it follow my song's tempo?**
Not yet. The real units cannot either: set TIME by ear, or by the milliseconds on the display
(60,000 divided by the tempo is one beat).

**The long delays sound duller than the short ones.**
In the two pedals the chip's clock runs slower for a longer delay, and it cannot carry what is above
half its clock. On Tape 70 they do not: the tape always runs at the same speed.

**The real Echoplex has no GAIN or DEPTH knob.**
GAIN is a trimmer behind a hole in its panel, the record level. DEPTH stands for the state of its
motor, belt and rollers.

**What are the Guts?**
The trimmers a technician sets on the real pedal, and a few parts: where the signal sits in the
delay chip's range, how loud the chip gives it back, how long the clock's longest delay is, how
fast the compander breathes; on the tape its speed, how much it can take and how close it runs to the
head. The panel shows the voltages they give and saves the values with your
project.

**Does it hiss, like the real ones?**
No. The chip's noise, its clock's whine and the tape's hiss are left out.

**Does it add latency?**
A tiny amount, which EchoLab reports to your DAW so it is compensated automatically.
</details>

---

## For developers

EchoLab is a JUCE plugin (C++20) around a small circuit simulator with no framework
dependencies (`core/`, shared by every PedalLab plugin). Each model is a chain of netlists solved
sample by sample with the nodal DK method; the bucket-brigade chip between them runs on its own
clock, band-limited on its way in and out, and the tape at its own, uneven speed.

| | |
|---|---|
| [docs/development.md](../../docs/development.md#echolab) | Source layout, the chip, the compander and the tape, validation |
| [docs/models.md](../../docs/models.md#echolab-the-bucket-brigade-chip-and-its-compander) | The research behind the models |
| [TODO.md](../../TODO.md) | What is next |

### Build from source

The [PedalLab README](../../README.md#build-from-source) builds every plugin. EchoLab's
artefacts are in `build/echolab/EchoLab_artefacts/Release/`; `build/tools/echoplugintest`
loads the VST3 or the LV2 like a DAW and checks it. `-DECHOLAB_ART=preview` builds with the quick
greybox art (see [Editor art](../../docs/development.md#editor-art)).

| Menu name | `id` | Source | Circuit's error vs SPICE |
|---|---|---|---|
| Dark 81 | `dm2` | Aion FX's documentation of its Amethyst, a DM-2 with nothing changed | within 0.2 % RMS, 1.1 % at 2.5 kHz |
| Warble 78 | `memoryman` | New Sensor's factory drawing of 1995, Howard Davis' calibration sheet of 1978, madbean's traces | within 0.1 % RMS, 1.2 % at 3 kHz |
| Tape 70 | `echoplex` | Norlin's service manual, Nortronics' specifications of its heads | within 0.1 % RMS, 0.6 % at 5 kHz |

The delay chip and the tape, which SPICE cannot run, are checked against their makers' data. None is
checked against a recording of a real unit yet.
