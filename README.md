# WahLab

A wah plugin (VST3 on Linux, macOS and Windows, and an Audio Unit on macOS) built from circuit simulation: every wah model is its real
schematic, solved sample by sample (nodal DK method, non-linear transistors), and
checked against an ngspice simulation of the same schematic.

Six models, chosen in the editor's model menu: one based on the Dunlop Cry Baby
GCB-95, three on vintage wahs from the guitarix schematics (Vox V847, Colorsound,
Maestro Boomerang), and two on the optical Morley Bad Horsie 2 in its two modes (see "Models" below; the menu uses its own names).
More leads are collected in `reference/collected/` and listed in `TODO.md`.

Product names are trademarks of their respective owners, who are not associated or
affiliated with WahLab and do not endorse it. They are used only to identify the
pedals whose circuits were studied.

## Layout

```
dsp/                    circuit simulation, no framework dependencies (library wahdsp)
  DKCircuit.*           generic solver: netlist in, samples out
  Dense.h               the solver's dense matrix type
  WahModel.h            what a wah model is: id, pot, taper, peak table, netlist function
  Wah.*                 runs any model: guitar/line source -> model -> amp input
  Source.*              guitar pickup models and DI compensation (same for every model)
  Measure.*             a model's impulse response, resonant peak and stability (plugin and wahtool)
  models/               one file per wah model, the list of all models (Models.cpp),
                        and the shared transistor parameters (Transistors.h)
plugin/                 JUCE plugin
  PluginProcessor.*     the processor: configuration, the oversampled circuit, the mix
  Parameters.*          the parameter layout and IDs (hosts and saved projects depend on them)
  PedalInput.*          expression pedal input: MIDI CC, auto range, learn
  PedalSetup.*          the pedal's learn, reset and status text, and saving them
  AutoWah.h             the auto-wah: envelope follower and LFO
  DryDelay.h            the dry signal, delayed to match the circuit's latency
  DevTuning.*           the dev panel's tweaks, background measurement and tuned model
  PluginEditor.*        the editor: rendered art, controls, display
  Art.*                 loading the art and its frames
  Controls.*            the controls; the art underneath is their look
  Overlays.*            the display and the gear, drawn over the art
  Theme.h               the colours, shared by the editor and its panels
  SettingsPanel.*       the gear's callout: expression pedal, quality, CPU
  DevPanel.*            the dev window, for dialing a model in by ear
  art/                  the editor's rendered art, release and preview (see Editor art)
tools/
  wahtool.cpp           offline engine checks (responses, transients, CPU), used by compare.py
  plugintest.cpp        loads the built VST3 like a DAW and checks it end to end
  editorshot.cpp        renders the editor to PNGs, one per model (layout checks)
  get-ngspice.sh        fetches ngspice into .tools/ (no root needed)
  collect-licenses.sh   the licence texts that go with every binary
reference/
  wahs.py               the models that have a SPICE reference (Python side of dsp/models/)
  spice/<id>.lib        each model's circuit as a SPICE subcircuit
  spice/transistors*.lib  transistor models: full (Gummel-Poon) and the engine's own
  run_sweep.py          SPICE sweep across the pot -> out/<id>/
  compare.py            engine vs SPICE -> out/<id>/validation.txt
  fit_gcb95.py          GCB-95 inductor losses and pedal taper from published measurements
  out/<id>/             reference curves, metrics, plots, validation report (tracked)
  collected/            third-party wah schematics, unmodified (see its README)
```

One rule ties the two sides together: the **pot position t** (0..1) is the
resistance between the wiper and the pot's end B, as a fraction of the track. The
C++ models, the SPICE subcircuits (`params: Pot=`), wahtool and the sweeps all use
it, so results line up column for column.

## Build and install

```sh
cmake -S . -B build              # fetches JUCE on the first run
cmake --build build -j
build/tools/plugintest "build/WahLab_artefacts/Release/VST3/WahLab.vst3"
cp -r "build/WahLab_artefacts/Release/VST3/WahLab.vst3" ~/.vst3/
```

On macOS the Audio Unit is in `build/WahLab_artefacts/Release/AU/WahLab.component`
(install it in `~/Library/Audio/Plug-Ins/Components/`); `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`
builds one binary for Apple Silicon and Intel Macs. On Windows, copy `WahLab.vst3` to
`C:\Program Files\Common Files\VST3\`.

`-DWAHLAB_LTO=ON` turns on link-time optimisation (slow links, no measurable gain).
`-DWAHLAB_ART=preview` builds the plugin with the quick preview art (see Editor art).

GitHub Actions (`.github/workflows/build.yml`) builds every platform on each push, runs
plugintest on the VST3 and auval on the Audio Unit, and keeps a zip per platform, with its
licences, as the run's artifacts.

## Editor art

The editor is rendered artwork of the pedal, made in Blender by `assets/pedal/build_pedal.py`,
in two qualities that each have folders of their own:

|              | preview                                   | release                                 |
|--------------|-------------------------------------------|-----------------------------------------|
| Look         | greybox: flat greys, no textures or lights | Cycles: materials, lights, reflections  |
| Size         | 1920 × 1288, 16 frames per knob sweep     | 3840 × 2576, 64 frames per knob sweep   |
| Render time  | about 20 seconds                          | hours                                   |
| Renders      | `assets/pedal/out/preview/`               | `assets/pedal/out/release/`             |
| Plugin art   | `plugin/art/preview/`, not committed      | `plugin/art/release/`, committed: ships |

```sh
blender -b -P assets/pedal/build_pedal.py -- art preview
blender -b -P assets/pedal/build_pedal.py -- art release
cmake -S . -B build -DWAHLAB_ART=preview    # build with the preview art; release is the default
```

`art release` picks up where an interrupted run stopped, and does nothing when
`plugin/art/release` was already rendered from the current pedal: the manifest records the
sha256 of each file the art was made from. CMake warns when the art a build uses is older than
the pedal, so render the release art again before a release. `-- scene` opens the pedal in
Blender's window, and `build/tools/editorshot <dir> --native` shows the editor at the art's
full resolution.

## Controls


- INPUT: SOURCE (buffered/line, single coil, humbucker: what the wah's input sees) and
  DRIVE (volts at full scale; loudness compensated).
- WAH: MODEL, RESPONSE (how the sweep follows the pedal), Q and RANGE. Q is a resistor
  across the tank inductor (the circuit's own Q resistor, or 33k where it has none):
  centre is stock, ±1 is 4x the conductance either way. RANGE scales the tank
  inductor, moving the sweep by up to an octave either way. Circuits that oscillate
  at some settings stop there (`WahModel::rangeMin`, `qMax`, mapped with `wahtool
  stability`): only the Boomerang, at high Q with the sweep moved down (Q +1 down to
  -4 semitones, stock Q to -12).
- OUTPUT: LEVEL, and BOOST, the gain the BOOST footswitch adds after the wah.
- AUTO: OFF, ENV (envelope follower: SENS, ATTACK, RELEASE) or LFO (RATE). The
  auto-wah moves the pedal by DEPTH: up from the heel, or down from the toe if negative.
- Footswitches: WAH ON/OFF (bypass with a 20 ms crossfade, the dry signal delayed to
  match the oversampling) and BOOST.
- The display opens the model menu, and shows the resonant peak, IN/OUT levels, and
  the value of the control being turned.
- Settings (the gear): expression pedal setup, quality, and the **dev panel**, for
  dialing a model in by ear (a window of its own). For the current model: pedal travel
  (taper base, heel and toe rotation; live) and the part values the model offers
  (`WahModel::parts`: the Boomerang's L1 loss and R2, the Bad Horsie 2's L1 loss and LDR
  range; the circuit is rebuilt when a slider stops, a short click). It shows the
  resonant peak and Q at heel, mid and toe for those values (`dsp/Measure.cpp`, in the
  background), and Copy puts the values on the clipboard. Saved with the project, per
  model; no extra CPU while playing. "Reset all" goes back to the model.

`build/tools/wahtool loudness` measures how loud each model plays (a plucked riff,
K-weighted, at 11 pedal positions) and the level trim that matches it to the GCB-95.

`build/tools/wahtool voicing` checks Q and Range on every model: the peak at heel,
middle and toe for each setting, whether it rings out, and a note held while both move.

## Reference and validation

```sh
uv run reference/run_sweep.py [id ...]   # SPICE curves, all models by default
uv run reference/compare.py [id ...]     # needs build/tools/wahtool
```

Status (`reference/out/<id>/validation.txt`, 96 kHz): every model but one is within
0.4 dB of SPICE with a line source (0.03 to 0.38 dB; the Bad Horsie 2 Contour 0.64 dB; 1.3 dB at most with a
single-coil pickup, from the pickup's resonance at 96 kHz), and within 1.5 % RMS
in the time domain at up to 2 V input, harmonics within about 0.5 dB.

## Adding a wah model

1. **SPICE.** Write `reference/spice/<id>.lib` with `.subckt <id> in out vcc params: Pot=0.5`
   (copy `gcb95.lib`: original designators in comments, the source in the header).
   Put new transistor types in both `transistors.lib` and `transistors_em.lib`.
   Add the model to `WAHS` in `reference/wahs.py`.
2. **Sweep.** `uv run reference/run_sweep.py <id>`. Check the curves against the
   published sweep range for that pedal. The run prints the model's `peakHz` table.
3. **C++.** Copy `dsp/models/GCB95.cpp` to `dsp/models/<Name>.cpp`: same netlist,
   `addPot` with end B where the SPICE `Pot` fraction goes, the taper and travel, and
   the `peakHz` table. Values that are estimates can go in `parts` (read by `build`
   from its `parts` argument): the dev panel then offers them for dialing in. Declare it in `Models.h`, add it to the list in `Models.cpp`
   and to `wahdsp` in `CMakeLists.txt`.
4. **Validate.** Build, then `uv run reference/compare.py <id>`. Commit `reference/out/<id>/`.
   Run `build/tools/wahtool loudness` and set the model's `levelTrimDb` to the trim it prints.
5. **Plugin.** Nothing to do: the model menu lists `models::all()`, and the plugin
   saves the choice by id. `build/tools/plugintest` checks every model through the
   VST3 against the engine; `build/tools/editorshot <dir>` shows the editor with it.

The `id` is permanent: it is stored in users' projects. Never rename or reuse one.

## Models

Sweep = the peak at heel and toe with the pedal mapping in the model's file;
Q and gain = at the pot's ends (line source, `reference/out/<id>/metrics.csv`).

| id | Menu name | Based on | Source | Sweep | Q toe..heel | Peak gain | Transistors |
|---|---|---|---|---|---|---|---|
| `gcb95` | Classic 95 | Dunlop GCB-95 | Cushychicken LTspice, fitted to CCRMA's measurement | 470 Hz - 2.16 kHz | 2.7 - 8.1 | +16..19 dB | MPSA18 |
| `v847` | Brit 67 | Vox V847 | guitarix, fixed to a measured V847 | 488 Hz - 2.2 kHz | 2.7 - 8.0 | +15..17 dB | MPSA18 |
| `colorsound` | Color 70 | Colorsound | guitarix, fixed to measured Sola Sound wahs | 323 Hz - 2.08 kHz | 4.0 - 14 | +21..24 dB | BC109C |
| `boomerang` | Boomer | Maestro Boomerang | guitarix, estimated inductor losses | 408 Hz - 1.34 kHz | 3.6 - 18 | +23..35 dB | BC368 |
| `badhorsie2` | Bad Pony 2 | Morley Bad Horsie 2 | Morley print, transcribed | 372 Hz - 1.85 kHz | 2.5 - 4.5 | +12..18 dB | 2N3904, TL074 |
| `badhorsie2contour` | Bad Pony 2 Contour | Morley Bad Horsie 2, Contour mode | Morley print, transcribed | the same, plus a fixed peak at 470 Hz - 3.3 kHz (CONTOUR) | 0.7 - 5.0 | +11..22 dB | 2N3904, TL074 |

The guitarix circuits (`reference/collected/guitarix-gschem/*.sch`) were netlisted
from the gschem files with the stock gEDA symbols, keeping every part and designator,
including the inductor DC resistance drawn on each. Caveats:

- guitarix gives the transistors only Is, Bf and Br (Ebers-Moll, no Early effect).
- The V847 and the Colorsound are fixed to measurements of real pedals (see "Real pedals
  measured" below): the V847 has a plain 100k pot (guitarix adds 10k at each end) and
  the inductor's losses, 100 ohm; the Colorsound loses R10 (1k from the pot to ground)
  and has 70 ohm of inductor losses. Their pedal travel is fitted to the measured heel
  and toe peaks, with the GCB-95's fitted taper (V847) and guitarix's a=5 (Colorsound).
- The Boomerang keeps guitarix's values and the GCB-95's first taper and travel
  estimate (10 % at mid rotation, 3..97 % of the pot): no measurement was found.
  Its base-to-tank resistor (R2) is 4.7k as on Maestro's schematic; units with 1.5k
  are reported too (freestompboxes.org thread 18099), and one forum post claims 1k.
- Inductor losses where no measurement checks them (Boomerang, Bad Horsie 2): the
  copper (40 ohm measured on a Boomerang coil; 12 ohm printed on Morley's drawing)
  plus 55 ohm of core loss, the typical value in the LCR-meter data behind the
  GCB-95's calibration (33..96 ohm over ten inductor types). An estimate; the fitted
  models (GCB-95, V847) show that the loss matters: without it heel Q is 2..3x too high.
- The Maestro Boomerang has the most resonant heel (Q 18, +35 dB; Q 33 without core loss).
- The circuits' levels differ by up to ~10 dB (the Boomerang loudest, 8.4 dB above the
  GCB-95). The plugin evens them out with a fixed gain after each circuit
  (`WahModel::levelTrimDb`), so every model plays about as loud as the GCB-95 over the
  pedal's travel; the engine, and so the SPICE validation, stays the bare circuit.

The Morley Bad Horsie 2 was transcribed from Morley's Rev A engineering print (twice,
independently, and the two netlists matched; source in `badhorsie2.lib`). It is the
first model with op-amps: the engine models a TL074 section as voltage-controlled
sources with a diode clamp on the output (`DKCircuit::addVcvs`, `addClamp`), the same
macro as the SPICE file. Caveats:

- The LDR's resistance range (1k..1M) and its law over the pedal travel (exponential)
  are assumptions: the print gives no value.
- Contour mode is its own model, `badhorsie2contour`: the wah through U2B, a second
  resonant filter whose peak the CONTOUR knob moves (P1, 470 Hz to 3.3 kHz). It is the
  first model with an extra knob (`WahModel::knobName`, `Wah::setKnob`). Its WAH LEVEL
  knob (P2, about 8 dB of level) is fixed at minimum: OUTPUT LEVEL does the same. Its
  `peakHz` is the wah's own, so the display and responses follow the moving peak. With
  CONTOUR fully up its error against SPICE grows with the sharp 3.3 kHz peak: 0.6 dB
  below 8 kHz at 96 kHz (0.14 dB at 192 kHz), against 0.3 dB with the knob lower.
- The optical on/off switch is left out (the wah is always engaged), and the JFET
  switch is reduced to F1's on-resistance, from a guessed 2N5484 card.
- About three times the GCB-95's CPU (10 % of one core at 96 kHz in `wahtool bench`).

## GCB-95 findings

- Across the pot the peak runs from **~2.2 kHz to ~410 Hz**, matching an independent
  LTspice analysis (~2.1 kHz and ~430 Hz). The pedal uses 470 Hz (heel) to 2.16 kHz (toe).
- The inductor's losses set the heel's Q. An ideal inductor gives Q 22 at the pot's end
  stop; with its measured losses (100 ohm in series, below) Q rises from ~2.7 (toe) to
  ~8 (heel), and peak gain is +16 to +19 dB.
- Calibration without a pedal (`reference/fit_gcb95.py`, `out/gcb95/fit.txt`, `fit_ccrma.png`)
  uses two published measurements:
  - CCRMA's response of a real GCB-95 at heel, middle and toe (J. O. Smith, "Digitizing
    the CryBaby"). The circuit matches the shape of all three curves within about 1 dB
    (as read off the figures) with the inductor's losses, against 2 dB without them at the
    heel. Fitted: 100..150 ohm of series loss, and the pedal mapping (an audio taper with
    20 % at mid rotation, the rack turning the pot through 1..89 % of its travel), which
    puts the peaks at 472, 868 and 2168 Hz against 470, 860 and 2275 Hz measured.
  - LCR-meter data of Dunlop inductors from the GCB-95's era (pedalpcb.com thread "Wah
    inductors: no hype, just measurements"): 15..18 ohm of copper, but 60..110 ohm of
    series loss at 400 Hz once the core's losses are counted.
  The model uses 100 ohm, where both agree.
- The transistors' current gain hardly changes the response
  (`out/gcb95/hfe_sensitivity.png`), so the passive parts set the sound.
- The MPSA18 is National Semiconductor's SPICE card (`reference/spice/transistors.lib`,
  source in its comment). It replaced a card written from memory: the response moved by
  under 0.05 dB and the harmonics by under 0.3 dB (GCB-95 and V847), because the wah runs
  its transistors at 0.2..0.4 mA, where both cards have a current gain of about 700..800.
- The input buffer of later revisions doesn't change the filter; it only changes how
  the pedal loads the guitar. Unbuffered, the pickup's inductance and the 68k input
  roll off the highs.
- The netlist was cross-checked against three independent ones in `reference/collected/`:
  LiveSPICE's GCB-95 (pin by pin, with `reference/livespice_net.py`), camilotejeiro's
  clone and guitarix's `wahwah.sch` (values). The wah core matches all three part for part.
  They differ only in the input buffer (LiveSPICE: 1.8 MΩ instead of 1 MΩ base bias, one
  transistor instead of a Darlington; not in the plugin's model), the MPSA18's current
  gain (Bf 236 and 1430 against the vendor card's 2365: within 1 dB, Q within 0.5;
  LiveSPICE's 236 looks like that card's "2.365K" misread), Q2's emitter resistor
  in the clone (470 instead of 390 Ω), and guitarix's supply (8.15 V: same filter, about
  15 % less headroom before clipping).

## Real pedals measured

Besides CCRMA's GCB-95, Helmholtz's bench measurements in the music-electronics-forum.com
thread 923600 (analyzer plots, 0.1 Vrms in) were read back from the plots' pixels;
`reference/measured.py` holds the numbers and checks the models against them
(`out/measured.txt`):

- **Vox V847**, whose circuit is the GCB-95's but for two resistors: heel 488 Hz, Q 7.9,
  toe 2196 Hz, Q 2.5. The model, with the GCB-95's 100 ohm of inductor loss, gives Q 7.8
  and 2.7 there, so a second real pedal confirms that loss (an ideal inductor gives ~20).
  Changing R2 from 1.5k to 2.2k raised the measured heel peak by 1.4 dB; the model, 1.6 dB.
  The model's peaks are 1..2.5 dB lower than measured; the heel is ~1 dB below the toe in
  both (CCRMA's 22 dB difference is not reproduced by any measurement here).
- **Sola Sound (Colorsound) wahs**: heel 324 Hz, toe 2.22 kHz (stock), and a 1977 original
  at 299 Hz..1.96 kHz. The toe is set by L1 and C7 alone (every other part moves it by
  1 % or less), which the 1977 variant's changes don't touch: the two units' toes differ
  by ±6 % from part tolerances, and the model's 2.09 kHz is their geometric mean. Its heel
  Q (14) sits between the two units' (7, measured while distorting, and 19).
- Helmholtz gives typical Q values for these wahs of 8..11 at the heel and 2.3..3.3 at
  the toe: the GCB-95 model has 7.8 and 2.7.
- The GCB-95's supply is 9 V with a 9.1 V zener across it and no series diode
  (GuitarPCB's GCB-95 analysis), so the models keep 9 V; guitarix's 8.15 V has no source.

### Open points

- The data behind the calibration are one measured pedal and LCR readings of loose
  inductors: a fit to a typical pedal, not to every pedal (pots and inductors vary).
- The inductor's losses are one fixed resistor, on purpose. The meter data split them
  into copper (12..18 ohm), a part growing with frequency (12..27 ohm per kHz) and a flat
  part (43..57 ohm at the meter's 0.6 V), which looks like core hysteresis and would
  then shrink with the voltage across the coil. A level-dependent model of that was
  tried (SPICE, December 2026) and dropped: the transistors clip before the coil sees
  more than ~0.15 V (3 V in, at the heel), so it gives 30..43 ohm, a heel Q near 12,
  where the real pedal measures ~8. Over the levels this circuit reaches, the loss acts
  as a fixed ~100 ohm; whatever makes it level-dependent, it is not audible here.
  The inductance varies with level and frequency too (the meters read 0.62..0.70 H on
  these coils, where the schematic says 0.5 H).
- The 500 mH inductor stays as drawn: at 0.65 H the toe would stop near 1.9 kHz, below
  CCRMA's measured 2.3 kHz. With 0.5 H the toe still falls 5 % short of it.
- CCRMA's heel peak is ~22 dB above its toe peak; the circuit gives about the same
  height at both. The figures' levels may not be comparable, so only shapes are fitted.

## License

Copyright © 2026 Patrick Demichiel. The code here is free software under the GNU General
Public License, version 3 or later ([LICENSE](LICENSE)). A built plugin also contains JUCE
(AGPLv3), so binaries are distributed as a whole under the GNU Affero General Public License,
version 3 ([LICENSE-AGPL-3.0](LICENSE-AGPL-3.0)). There is no warranty.

Third-party components are listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). If you
pass a binary on, include its `licenses` folder; `tools/collect-licenses.sh <folder>` creates it.
