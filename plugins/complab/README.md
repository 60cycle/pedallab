<div align="center">

<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../docs/images/complab-logo-light.svg">
    <img src="../../docs/images/complab-logo-dark.svg" alt="CompLab" width="432">
  </picture>
</h1>

**Four classic compressor pedals in one plugin, each one rebuilt from its real circuit.**

<img src="../../docs/images/complab.jpg" alt="The CompLab plugin: a petrol compressor pedal with knobs for source, drive, model, EQ, sustain, volume and level, a display and a footswitch" width="760">

VST3 for Windows, macOS and Linux · Audio Unit for macOS · LV2 for Linux · Free and open source

[The compressors](#the-compressors) · [How it works](#how-it-works) · [Download](#download) · [Quick start](#quick-start) · [Controls](#controls) · [For developers](#for-developers)

</div>

## The compressors

| In the menu | Based on | What it does | Try it for |
|---|---|---|---|
| **Dyna Comp** | MXR Dyna Comp | Lets the pick through, then clamps down and holds the note. Start here. | Funk and country picking, long clean leads |
| **Ross Comp** | Ross Compressor (the grey one) | The same circuit with quieter bias lines and more gain: it grabs softer notes too. | Smooth sustain, slide |
| **Squeezer** | Dan Armstrong Orange Squeezer | Recovers in a tenth of a second instead of seconds, so every note gets its own squeeze. One knob. | Chords and rhythm, a push into an amp |
| **Diamond** | Diamond Compressor (the original of 2005) | Light does the work: an LED shines on a photocell that turns the sound down. Smooth and clean, with a tone control. | Evening out a clean sound without hearing it work |

All four play at about the same volume, so switching compares the sound, not the level.

<sub>Product names are trademarks of their owners, who are not affiliated with CompLab and do
not endorse it. They are named only to say which pedal's circuit each model was built from.</sub>

## How it works

A compressor turns loud notes down and leaves quiet ones alone, so a note seems to ring longer. In
these pedals a small capacitor remembers how loud you just played, and its voltage sets the gain.
How fast it fills and empties is the pedal's feel.

Most compressor plugins calculate that gain with a formula. CompLab rebuilds the *pedal*:

1. **The real circuit.** Each model starts from the pedal's circuit diagram, with every part and
   its value.
2. **Calculated live.** For every sample of your audio, the plugin works out what the electricity
   in that circuit does, the part that listens included. Attack, release and the slight growl on
   low notes come out of the circuit.
3. **Checked against SPICE.** Every model is compared with SPICE, the simulator electronics
   engineers use to design circuits, through the attack and the release, from a whisper (2 mV on
   the Dyna and the Ross) to a hot pickup (1 V).

## Download

CompLab comes with the PedalLab installer: see [Download](../../README.md#download).

## Quick start

1. **Put CompLab early**: after your guitar, before drives and the amp.
2. **Set SOURCE** to match what comes in: **SC** for a single-coil guitar, **HB** for
   humbuckers, **BUF** if anything sits before it (another pedal, a line signal).
3. **Match DRIVE** to your guitar: click IN on the display, pick your pickups and play for a
   few seconds, your loudest parts too. A compressor reacts to level, so this matters here.
4. **Pick a model** by clicking the display, or with the MODEL knob.
5. **Turn SUSTAIN** and watch **GR** on the display: how many dB the pedal holds you down.
6. **Set VOLUME** so the pedal is as loud on as off.

## Controls

| | Control | What it does |
|---|---|---|
| **Input** | SOURCE | What feeds the pedal: **BUF** (a buffer or line signal), **SC** (single coils) or **HB** (humbuckers). |
| | DRIVE | How hard your recording hits the circuit: at 0 dB a full-scale signal is 1 V, a hot pickup. More of it is more compression. Click IN on the display to match it to your guitar. |
| **Comp** | MODEL | Which of the four compressors. |
| | SUSTAIN | How much it compresses (the Dyna Comp's Sensitivity, the Diamond's Compression). Taped over on the Squeezer, which has none: DRIVE sets how hard it works. |
| | EQ | The Diamond's tone: left for more bass and less treble, right for the opposite, flat in the middle. Taped over on the others, which have none. |
| | VOLUME | The pedal's volume (Output on the Dyna Comp, Level on the Ross). On the Squeezer, the trimmer inside. |
| **Display** | GR | Gain reduction: how far the pedal holds the signal down at this moment, in dB. |
| **Output** | LEVEL | Output volume, after the pedal. |
| **Footswitch** | COMP ON/OFF | The compressor on or off. |
| **Top bar** | Presets | Factory presets for each model, and your own. The arrows, or the wheel over it, step through them; a click opens the list, with Save, Import and Export. EDITED: changed since it was loaded. A preset leaves SOURCE and DRIVE alone, unless you saved it with the input. |
| | A/B | Two settings to flip between with one click, saved with the project. The copy button puts the one playing into the other. |
| | Blind | Hides which of A and B plays, as X and Y shuffled after every pick, and the pedal with it: pick the one you prefer by ear, then Reveal. |
| **Gear ⚙** | Quality | *Normal* (the default) runs the circuit at 88-96 kHz; *High* at 176-192 kHz, the most faithful, for more CPU. |
| | Match DRIVE | Pick your pickups (Single coil, Humbucker or Buffered: that sets SOURCE) and play for a few seconds: DRIVE is set so your loudest playing hits the circuit as vintage pickups of that kind would, about 0.45 V for a single coil, 0.85 V for a humbucker, 0.63 V buffered. Also from IN on the display. Kept for this computer: every new instance of every lab starts matched, and switching SOURCE moves DRIVE with it. Your projects keep their own DRIVE. Clips? Turn your interface's input gain down and match again. |
| | Guts | The current model's parts, for dialing it in by ear (see Questions). |
| | About | The version, and links: updates, reporting a bug, supporting PedalLab on Ko-fi. When a newer PedalLab is out, a tag beside the gear says so ("9.9.0 OUT"): click it for the settings, with a Download button. |
| | Updates | Opening the gear asks GitHub, once a session, whether a newer PedalLab is out, and shows it with a Download button. Nothing else is sent. |

<details>
<summary><b>Questions</b></summary>

**Which compressor should I start with?**
Dyna Comp, with SUSTAIN around the middle.

**It adds hiss.**
A quiet input gets up to 39 dB of gain, and your recording's noise with it, as on the real pedals.
Turn SUSTAIN down, or put CompLab before anything noisy.

**Where are the attack, release and ratio knobs?**
The pedals have none: those are set by their parts. The Guts have the parts that set them.

**What are the Guts?**
The parts that matter most to the feel: the capacitor and resistor that set the release, the
trimmers, the transistors. The panel shows the bias voltages they give and saves the values with
your project.

**Does it add latency?**
A tiny amount, which CompLab reports to your DAW so it is compensated automatically.
</details>

---

## For developers

CompLab is a JUCE plugin (C++20) around a small circuit simulator with no framework
dependencies (`core/`, shared by every PedalLab plugin). Each model is a netlist, side chain
included, solved sample by sample with the nodal DK method and non-linear transistor, JFET, diode,
OTA and photocell models.

| | |
|---|---|
| [docs/development.md](../../docs/development.md#complab) | Source layout, the gain reduction, validation |
| [docs/models.md](../../docs/models.md#complab-dyna-comp-and-ross) | The research behind the models |
| [TODO.md](../../TODO.md) | What is next |

### Build from source

The [PedalLab README](../../README.md#build-from-source) builds every plugin. CompLab's
artefacts are in `build/complab/CompLab_artefacts/Release/`; `build/tools/compplugintest` loads the
VST3 or the LV2 like a DAW and checks it. `-DCOMPLAB_ART=preview` builds with the quick greybox art
(see [Editor art](../../docs/development.md#editor-art)).

| Menu name | `id` | Source | Error vs SPICE, attack included |
|---|---|---|---|
| Dyna Comp | `dynacomp` | geofex.com's drawing, in Nash Reilly's LTspice file | 0.31 % RMS |
| Ross Comp | `ross` | Fuzz Central's drawing | 0.32 % RMS |
| Squeezer | `squeezer` | General Guitar Gadgets' drawing and measured voltages | 1.35 % RMS |
| Diamond | `diamond` | Aion FX's Quartz documentation, checked against madbean's Rough Cut | 0.44 % RMS |

None is checked against a real unit yet.

## License

CompLab is part of [PedalLab](../../README.md) and shares its licence: GPLv3 or later for the
code, AGPLv3 for built plugins (they contain JUCE). See the [PedalLab README](../../README.md#license).
