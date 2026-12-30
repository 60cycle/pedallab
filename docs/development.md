# Developing PedalLab

Everything needed to work on the plugins: the source layout, the editor art, what each
control does inside the circuit, and how a model is checked and added. WahLab comes first;
FuzzLab, PhaseLab, CompLab, SpringLab and EchoLab, which work the same way, are at the end. The research behind
the models themselves is in [models.md](models.md); building from source is in the
[README](../README.md#build-from-source).

## Layout

```
core/                   shared by every plugin, no framework dependencies (library pedalcore)
  dsp/DKCircuit.*       generic solver: netlist in, samples out
  dsp/Dense.h           the solver's dense matrix, and the solves and products it runs on it
  dsp/Exp.h             e^x of four numbers at once, with the bits of glibc's exp (Exp.LICENSE.txt: Arm's)
  dsp/Pow.h, Log1p.h    x^y and ln(1 + x) likewise (Arm's too, and Sun's: Log1p.LICENSE.txt)
  dsp/Tanh.h            tanh x and cosh x likewise (Sun's too)
  dsp/Divisor.h         x / d in half the time, to the bit, where d is known beforehand
  dsp/Lanes.h           numbers side by side, for equations that several devices of a kind go through at once
  dsp/Source.*          the guitar (pickup, volume pot, cable) and DI compensation (same for every pedal),
                        and an engine's config (EngineConfig) and input stage
  dsp/Pot.h             potentiometers in a netlist, and knob tapers
  dsp/Transistors.h     transistor, JFET and diode parameters, the engine's side of spice/transistors_em.lib
  dsp/OpAmp.h           the op-amp macro models (an amplifier and a follower, output clamped at the rails)
  dsp/Parts.h           a part value the Guts panel may change (PartSpec), saved by its key
  dsp/Model.h           what the labs' models share: a knob (KnobSpec), a probe and its bias,
                        finding a model by id
  spice/transistors*.lib  transistor and diode models: full (Gummel-Poon) and the engine's own
  spice/opamps.lib      the op-amp macros, the SPICE side of dsp/OpAmp.h
  spice/ngspice.py      what the labs' reference scripts share: ngspice, found when first needed,
                        a deck run at looser tolerances until it succeeds, harmonics, RMS error
  plugin/               JUCE code every plugin shares (library pedalplugin):
    LabProcessor.*      the processor's base: buses, state, the model's id, the meters
    LabParameters.*     the parameters every lab has (Source, Drive, Output, Quality) and a knob's
    CircuitLab.*        every lab's processor: the model, its Guts part values, the rebuilds,
                        the oversampled circuit behind the footswitch, the expression pedal
    ModelLab.h          the processor of a lab whose models are an engine with knobs by role
                        (FuzzLab, PhaseLab): the knobs, the engines, the bias
    StereoCircuit.h     the circuit oversampled, an engine per channel (one for a mono source)
    Bypass.h            the on/off footswitch's crossfade with the delayed dry signal, the level
    PedalEditor.*       the editor's base: the top bar over the pedal art, its knobs, toggles,
                        switches and treadle, the MODEL knob and menu, the display (its title row,
                        value and meters; every lab's frame but WahLab's), the Guts window
    Art.*, Controls.*, Screen.*  the rendered art, the controls over it, the display
    ArtFolder.*, ArtNotice.*  where the art is installed (see Editor art), and what the editor
                        shows when it isn't
    TopBar.*            the bar over every pedal: A/B, copy, blind, the preset window, the gear
    PresetMenu.cpp      the bar's menu: the preset list, save, rename, delete, import, export
    Dialogs.*           the bar's boxes in a callout: the copy question, naming a preset
    Toast.h             a line over the pedal for a moment: what an action did
    Presets.*           the presets: the factory presets (each lab's plugin/FactoryPresets.cpp)
                        and yours, their files (see Presets and A/B)
    Sounds.*            what a preset and an A/B slot hold: a sound, captured, played,
                        compared, read and written as a preset file
    AbSlots.*           the A/B slots, kept in the state
    MakerFolder.*       the 60 Cycle folder in the user's application data, each lab's folder
                        and the settings files every lab shares there (the support card's);
                        PEDALLAB_HOME moves it, and the test tools
                        give each run a new, empty one (tools/Sandbox.h)
    BlindTest.*         blind mode: X and Y shuffled, the veil over the pedal, the reveal
    GutsPanel.*         the Guts panel's base: a row per value, readout, Copy and Reset all
    PartTweaks.*, PartsPanel.*  the part values a Guts panel changed, kept per model in the
                        state, and the panel for a lab whose Guts are part values (FuzzLab, PhaseLab,
                        CompLab)
    Settings.*          the gear's callout as grouped cards: the lab's own setup, Sound (Quality
                        and CPU load, CpuMeter.h; matching DRIVE), the Guts and About rows, the
                        update or else the Ko-fi notice; the cards' pieces (switch, segments)
    About.*             About, from the settings: the 60 Cycle logo, the version, links, licence
    UpdateCheck.*       asks GitHub for the latest release, once a session as a window opens (the
                        top bar's tag and the settings' notice)
    Icons.h             the bar's and the settings' icons
    PedalInput.*, PedalSetup.*  the expression pedal (WahLab's wah, PhaseLab's speed, FuzzLab's
                        guitar volume): MIDI CC, auto range, Learn, Reset, Connected, its status;
                        its setup is the project's only
    ExpressionSettings.*  the expression pedal's part of the gear's callout
    PedalGlass.*        the pedal on glass: what it listens to, where it is, its range, Invert;
                        the same in the gear's panel and the first-open question
    PedalQuestion.*     the first-open question from the gear: listens from the start (Learn),
                        Done or No pedal; asked until the project has an answer
    DriveMatch.*        matching DRIVE to the guitar: hearing the playing, each SOURCE's pickup
                        level, the guitar's level kept per computer, a new instance starting
                        matched, DRIVE following SOURCE
    DriveMatchPanel.*   its callout, from the gear's row or a click on the display's IN: the
                        player's pickups (SOURCE), listens from the start, sets DRIVE, Undo
    Theme.h, Look.*     the design system in code: its colours, type and the pieces drawn in
                        several places (Theme.h), and the look JUCE draws with in the editor and
                        the Guts window: buttons, callouts, menus, tick boxes, controls' colours
                        (Look)
  tools/                what every lab's plugintest (PluginTest.h: the host, and the checks every
                        lab, or every lab with an expression pedal, makes) and editorshot
                        (EditorShot.h) share, and the offline tools' arguments and output files
                        (Args.h), tran command (Transient.h), WAV files (Wav.h), loudness
                        (Loudness.h) and CPU benchmark (Bench.h)
    pedaltest.cpp       the expression pedal's Learn, Invert and Reset, which no host reaches
                        (they start from the settings), on a stand-in lab (build/tools/pedaltest)
    presettest.cpp      the presets and A/B slots as the top bar drives them, on a stand-in lab
                        (build/tools/presettest)
    matchtest.cpp       matching DRIVE (DriveMatch.h), which no host reaches either: the listener,
                        the pickups' levels, the level kept, DRIVE following SOURCE, on a
                        stand-in lab (build/tools/matchtest)
    arttest.cpp         finding a lab's art (ArtFolder.h), on made-up folders; with arguments, that
                        this computer has it installed (build/tools/arttest)
plugins/wahlab/         the WahLab plugin, everything in it is wah-specific
  CMakeLists.txt        the wah engine (library wahdsp), the plugin and its tools (pedallab_add_lab)
  dsp/                  the wah engine, no framework dependencies
    WahModel.h          what a wah model is: id, pot, taper, peak table, netlist function
    Wah.*               runs any model: guitar/line source -> model -> amp input
    Measure.*           a model's impulse response, resonant peak and stability (plugin and wahtool)
    models/             one file per wah model, and the list of all models (Models.cpp)
  plugin/               JUCE plugin
    PluginProcessor.*   the processor (core's CircuitLab): the pedal curve, the auto-wah, Q,
                        Range and Contour, the boost
    Parameters.*        the parameter layout and IDs (hosts and saved projects depend on them)
    AutoWah.h           the auto-wah: envelope follower and LFO
    WahGuts.*           the Guts panel's pedal travel, background measurement and tuned model
    PluginEditor.*      the editor (PedalEditor): its knobs, the rocker, the wordmark
    FactoryPresets.cpp  the factory presets, and the parameters a preset leaves alone
    Overlays.*          the display's rows and its resonant peak, drawn over the art
    WahGutsPanel.*      the Guts panel (GutsPanel), for dialing a model in by ear
    art/                the editor's rendered art, release and preview (see Editor art)
  assets/pedal/         the Blender pedal the art is rendered from
  tools/
    wahtool.cpp         offline engine checks (responses, transients, CPU), used by compare.py
    plugintest.cpp      loads the built VST3 or LV2 like a DAW and checks it end to end
                        (build/tools/wahplugintest)
    editorshot.cpp      renders the editor to PNGs, one per model, its panels and the top bar's
                        presets, A/B and blind mode (layout checks; build/tools/waheditorshot)
  reference/
    wahs.py             the models that have a SPICE reference (Python side of dsp/models/)
    spice/<id>.lib      each model's circuit as a SPICE subcircuit
    run_sweep.py        SPICE sweep across the pot -> out/<id>/
    compare.py          engine vs SPICE -> out/<id>/validation.txt
    fit_gcb95.py        GCB-95 inductor losses and pedal taper from published measurements
    measured.py         the other models against measurements of real pedals -> out/measured.txt
    out/<id>/           reference curves, metrics, plots, validation report (tracked)
    collected/          third-party wah schematics, unmodified (see its README)
plugins/fuzzlab/        the FuzzLab plugin, laid out like WahLab (see FuzzLab below)
plugins/phaselab/       the PhaseLab plugin, laid out like FuzzLab (see PhaseLab below)
plugins/complab/        the CompLab plugin, laid out like FuzzLab (see CompLab below)
plugins/springlab/      the SpringLab plugin, laid out like FuzzLab (see SpringLab below)
plugins/echolab/        the EchoLab plugin, laid out like FuzzLab (see EchoLab below)
bench/history.csv       the CPU benchmark's recorded runs: the solver's work (see CPU benchmark);
                        bench.py writes the rest: README.md and cpu.svg (CPU use for GitHub,
                        tracked) and report.html (not tracked)
tools/
  bench.py              the CPU benchmark of every model: table, history, report, CI check
  bench-report.html     the report's page, bench.py fills in the data
  get-ngspice.sh        fetches ngspice into .tools/ (no root needed)
  collect-licenses.sh   the licence texts that go with every binary
```

Commands run from the repository root. CMake builds each plugin into `build/<plugin>/` and
every tool into `build/tools/`. A path below without `core/`, `tools/` or `build/` in front
is in `plugins/wahlab/`.

One rule ties the two sides together: the **pot position t** (0..1) is the
resistance between the wiper and the pot's end B, as a fraction of the track. The
C++ models, the SPICE subcircuits (`params: Pot=`), wahtool and the sweeps all use
it, so results line up column for column.

What hosts know a plugin and its controls by never changes once released, in any format:
`PLUGIN_MANUFACTURER_CODE` and `PLUGIN_CODE` (VST3, Audio Unit) and `LV2URI` (LV2) in each
lab's `CMakeLists.txt`, and the parameter IDs in its `plugin/Parameters.*`. A saved project
finds the plugin by the first, and its automation by the IDs: rename or remove an ID and the
automation on it is lost, in every format (the plugin's own saved state still loads). Adding
parameters, reordering them and changing the names they show are safe.

## Editor art

Each lab defines its layout in `plugins/<lab>/assets/pedal/build_pedal.py`. The Blender scene,
textures, frame exporter and CMake checks live in `core/assets/pedal/`, a Python package whose
`__init__.py` lists its modules (layout, geometry, materials, controls, model, stage, art).
WahLab keeps the treadle in `rocker.py`; PhaseLab's speed pedal, a freestanding expression
pedal on the floor to its right with its lead, is `core/assets/pedal/expression.py`. Each lab
exports two qualities into separate folders.

|              | preview                                   | release                                 |
|--------------|-------------------------------------------|-----------------------------------------|
| Look         | greybox: flat greys, no textures or lights | Cycles: materials, lights, reflections  |
| Size         | 1920 × 1288, 16 frames per knob sweep     | 3840 × 2576, 64 frames per knob sweep   |
| Render time  | about 20 seconds                          | hours                                   |
| Renders      | `assets/pedal/out/preview/`               | `assets/pedal/out/release/`             |
| Plugin art   | `plugin/art/preview/`, not committed      | `plugin/art/release/`, committed: ships |

```sh
blender -b -P plugins/wahlab/assets/pedal/build_pedal.py -- art preview
blender -b -P plugins/wahlab/assets/pedal/build_pedal.py -- art release
blender -b -P plugins/fuzzlab/assets/pedal/build_pedal.py -- art preview
blender -b -P plugins/fuzzlab/assets/pedal/build_pedal.py -- art release
blender -b -P plugins/phaselab/assets/pedal/build_pedal.py -- art preview
blender -b -P plugins/phaselab/assets/pedal/build_pedal.py -- art release
blender -b -P plugins/complab/assets/pedal/build_pedal.py -- art preview
blender -b -P plugins/complab/assets/pedal/build_pedal.py -- art release
blender -b -P plugins/springlab/assets/pedal/build_pedal.py -- art preview
blender -b -P plugins/springlab/assets/pedal/build_pedal.py -- art release
blender -b -P plugins/echolab/assets/pedal/build_pedal.py -- art preview
blender -b -P plugins/echolab/assets/pedal/build_pedal.py -- art release
cmake -S . -B build -DWAHLAB_ART=preview    # build with the preview art; release is the default
```

The table gives WahLab’s dimensions. FuzzLab and CompLab use 1920 × 1440 for preview and
3840 × 2880 for release. PhaseLab uses 2560 × 1280 and 5120 × 2560, respectively: its frame is 1920 and
3840 wide, and the speed pedal's floor (`extra_width`) adds a third on the right.

FuzzLab's CMake option is `-DFUZZLAB_ART=preview`, PhaseLab's `-DPHASELAB_ART=preview`,
CompLab's `-DCOMPLAB_ART=preview`, SpringLab's `-DSPRINGLAB_ART=preview`,
EchoLab's `-DECHOLAB_ART=preview`.
FuzzLab's pedal has VOLUME and FUZZ knobs; a model's third knob (the Big Muff's Tone) is a
slider on the display, like WahLab's Contour. PhaseLab's has SPEED and DEPTH, and a Mode
switch whose position names the editor prints, as each model names them. The manifest's
`layout_width` is the frame's width without that floor: the editor's layout units span it (2370
of them). Its `display` gives the glass inside its bezel: its rectangle and its corner radius, so
that the editor draws the same shape over it. Its `height_mm` is the frame's real height. The
editor opens every pedal at the same scale (WahLab's 363.6 mm at 795 px), so FuzzLab,
PhaseLab and CompLab, the smaller pedals, open in smaller windows, and the floor's boards match across labs.

`art` does nothing when that quality's art was already rendered from the current pedal (the
manifest records the sha256 of each file it was made from), and `art release` picks up where an
interrupted run stopped. When the art a build uses is older than the pedal, CMake renders it
again as it configures. Release art takes hours, so build with the preview art (above) while
working on the pedal. Without Blender, as on CI, the build takes the art as it is.
`-- scene` opens the pedal in Blender's window,
and a lab's editorshot with `--native` (`build/tools/waheditorshot <dir> --native`) shows the
editor at the art's full resolution.

The plugin shows the renders as JPEG XL, which `core/assets/pedal/export_art.py` encodes (with
[uv](https://docs.astral.sh/uv/), which a render needs) and libjxl decodes (`Art.cpp`; CMake fetches
it). The script is no input of the renders: after changing its quality, export the art again
from the renders the last run left in `out/`, without rendering:

```sh
uv run core/assets/pedal/export_art.py plugins/phaselab/assets/pedal/out/release plugins/phaselab/plugin/art/release
```

The pictures are files beside the plugin, not in its binary, so that a download has each lab's once
however many formats and kinds of processor it holds. The plugin looks for `art/<Lab>` in these
places, in this order (`ArtFolder.cpp`):

| Where | Who puts it there |
|---|---|
| its own bundle: `Contents/Resources/art`, in an LV2 `art` | the build (`PEDALLAB_ART_IN_BUNDLE`): on Windows, which has one format, and in a developer's build, which is copied by hand |
| macOS: `~/Library/Application Support/60 Cycle/PedalLab/art` | by hand, from the zip |
| macOS: `/Library/Application Support/60 Cycle/PedalLab/art` | the `.pkg`, with either format of the lab |
| Linux: `~/.local/share/pedallab/art` | `get.sh`, or by hand from the zip |
| Linux: `/usr/local/share/pedallab/art`, `/usr/share/pedallab/art` | a distribution's package |

The binary holds the art's `manifest.json`, and takes only pictures that have the very same one:
others were rendered from another pedal, their controls or their look elsewhere. Nor does it take a
folder with any picture missing, a copy cut short. So a release that leaves a lab's art as it was
works with the art already installed. Without art that fits, the plugin plays as ever and the editor shows a notice in the pedal's place (`ArtNotice`), which says
whether there is none or another version's, and what to do. It looks again each time it opens. A
lab's editorshot has its art in `build/tools/art`, and draws both notices (`art-missing.png`,
`art-other-version.png`).

The bundles of a macOS release have no art in them, so signing one covers all it holds; the art is
plain data, which needs no signature of its own beyond the `.pkg`'s.

In the window every picture is resampled once, to the size it has on screen, and copied from then
on (`Fitted` in `Art.h`, `PedalEditor::paintArt`). So only a control's first time in a position is
slow, when its frame is read and decoded. The frames seen stay in memory until the window changes
size or closes. For a control that has been all the way round, in the window as it opens on a screen at
200 %, that is 11 MB for a knob, 137 MB for WahLab's pedal and 190 MB for PhaseLab's, the most a
control may keep (`kKeptBytes`); at 100 % it is a quarter of that. What moves by itself on a
display (the meters, the sweep, the gain reduction) repaints only its row (`repaintRow`). Whatever
else a display shows has to repaint it when it changes (`repaintDisplay`): nothing else does.

## Presets and A/B

Every lab has them, from `core/plugin` (Presets.h, AbSlots.h, TopBar.h, BlindTest.h); a lab only
lists its factory presets and the parameters that are setup, not sound (`plugin/FactoryPresets.cpp`).

- A sound is the model, every parameter but Quality, the setup (the expression pedal and
  MIDI) and the footswitches, and the model's Guts values: every one, its own too, so a preset
  sounds the same after an update changes a model's own values (factory presets hold none, and
  follow them). Loading a preset sets them, the other models' stay, and the Guts panel lights
  only those that differ from the model's. SOURCE and DRIVE are in it only if saved with the
  input (the save box asks; off by default, and factory presets never hold them), so a preset
  keeps your guitar's level. EDITED compares with the preset loaded, leaving out what moves
  while playing (the wah's pedal, FuzzLab's GUITAR).
- A preset file (`.preset`) is the sound as XML: the lab, the model, a value per parameter in
  its own units (left out: the default), and the Guts values (a `guts` child with a node for the
  model, keys as in the state's). Yours live in `60 Cycle/<Lab>/Presets` in the user's
  application data (`~/.config` on Linux, `~/Library/Application Support` on macOS, `%APPDATA%`
  on Windows). Import takes `.preset` files and zips of them; a name you already have gets a
  number.
- A saved project does the same: it holds every Guts value of the model playing and of those
  with values changed, and restoring it keeps in the state only those that differ from the
  model's (`LabProcessor`).
- Each part's value is saved by its key (`PartSpec::key`), so parts can be added, reordered or
  renamed; a key never changes once released.
- A/B: the slot playing is the plugin's parameters; the other is a sound, kept in the state's
  `ab` child, so it is saved with the project. Flipping applies only what differs, and rebuilds
  the circuit only for a new model or Guts values.
- Blind mode shuffles which slot is X and Y after every pick, and covers the pedal with a blurred
  picture taken when it starts, so nothing on screen follows the slot playing.

## Controls, inside the plugin

What each control does to the circuit. The [README](../plugins/wahlab/README.md#controls) says what they do to the sound.

- INPUT: SOURCE (buffered/line, single coil, humbucker: what the wah's input sees) and
  DRIVE (volts at full scale; loudness compensated).
- WAH: MODEL, RESPONSE (how the sweep follows the pedal), Q and RANGE. Q is a resistor
  across the tank inductor (the circuit's own Q resistor, or 33k where it has none):
  centre is stock, ±1 is 4x the conductance either way. RANGE scales the tank
  inductor, moving the sweep by up to an octave either way. Circuits that oscillate
  at some settings stop there (`WahModel::qMax`, mapped with `wahtool stability`): only
  the Boomerang, at high Q with the sweep moved down (Q +1 down to -4 semitones, stock Q
  to -12).
- OUTPUT: LEVEL, and BOOST, the gain the BOOST footswitch adds after the wah.
- AUTO: OFF, ENV (envelope follower: SENS, ATTACK, RELEASE) or LFO (RATE). The
  auto-wah moves the pedal by DEPTH: up from the heel, or down from the toe if negative.
- Footswitches: WAH ON/OFF (bypass with a 20 ms crossfade, the dry signal delayed to
  match the oversampling) and BOOST.
- The display opens the model menu, and shows the resonant peak, IN/OUT levels, and
  the value of the control being turned.
- Settings (the gear): expression pedal setup, quality, and the **Guts**, for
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
uv run plugins/wahlab/reference/run_sweep.py [id ...]   # SPICE curves, all models by default
uv run plugins/wahlab/reference/compare.py [id ...]     # needs build/tools/wahtool
```

Status (`reference/out/<id>/validation.txt`, 96 kHz): every model but one is within
0.4 dB of SPICE with a line source (0.03 to 0.38 dB; the Bad Horsie 2 Contour 0.64 dB; 1.3 dB at most with a
single-coil pickup, from the pickup's resonance at 96 kHz), and within 1.5 % RMS
in the time domain at up to 2 V input, harmonics within about 0.5 dB.

## CPU benchmark

```sh
tools/bench.py              # every model, best of 5: a table and bench/report.html (about 2 min)
tools/bench.py --open       # ... and open the report
tools/bench.py --record     # ... and add its counts to bench/history.csv: commit it
tools/bench.py --check      # Newton iterations and fallbacks against the history (CI)
```

It builds every lab's tool (wahtool, fuzztool, phasetool, comptool, springtool, echotool)
into `build/bench/` (Release, no JUCE) and runs their `bench` command (`core/tools/Bench.h`), pinned
to one core. Every model plays the same 4 s: a plucked riff at 0.3 V, then at 1.5 V for the
transients, every control sweeping, at the circuit rates of both Quality settings (96 and
192 kHz), one channel. Per model:

- **% of one core**, the best of the runs.
- **Slowest block**: the slowest 1.33 ms (a 64-sample buffer at 48 kHz) against its real-time
  budget. Over 100 % is a dropout on one core. It moves by about 10 % between runs.
- **Instructions per sample**, from the CPU's counter, on average and in the **busiest block**
  (the block that needs the most: what makes the slowest block slow, as a count). All the work,
  the solver's and around it: an iteration made cheaper shows here. The same, to the
  instruction, on any machine for the same build; a new compiler moves them.
- **Newton iterations per sample**, on average and in the busiest block, the **full** ones
  among them (those that build and factor the step's matrix; in the largest circuits the rest
  reuse the last one's, see the chord method below), and **fallbacks** (samples whose Newton
  solve did not converge in 60 iterations and fell back to finding a latch's flip, many times
  the cost). Counts too, the same on any machine, run to run.

A run needs the CPU's counter: Linux, and `kernel.perf_event_paranoid` at 2 or less (Ubuntu's
default is 4). bench.py stops with the two commands that allow it:

```sh
sudo sysctl kernel.perf_event_paranoid=2                                   # this boot
echo kernel.perf_event_paranoid=2 | sudo tee /etc/sysctl.d/60-perf.conf    # every boot
```

`--check` needs only the iterations and fallbacks, so CI (whose runners have no counter) runs
it without.

The history (`bench/history.csv`) keeps only the counts, with the compiler that built them, so
it means the same on any machine; the times mean something only on the one that measured them,
and no file keeps them.

The report (`bench/report.html`, opens from disk) shows the current run: its % of one core,
its slowest block as a meter against its budget, its instructions and iterations against the
last recorded run (▲ past +2 % instructions, or where `--check` would fail). Then a chart per
model over the recorded runs, of its instructions or iterations per sample, on average or in the
busiest block, or its fallbacks; the current run, not recorded, is a hollow point.
Record a run after a change that moves the counts, so the history says where.

`bench/README.md`, with its chart (`cpu.svg`, in the plugins' panel look), is the CPU use of
every model for the plugins' users, from the latest recorded run, on the machine it names.
`--record` writes it; commit it with the history. The lab READMEs link to it.

CI runs `--check` on Linux: it fails when a model's iterations, all or full, on average or in the
busiest block, rise more than 5 % above its last recorded run, or its fallbacks rise. When the rise is intended (a
more faithful circuit that costs more), record a run and commit it with the change.

## Releasing

`/release` in Claude Code (`.claude/skills/release`), or `tools/release.py` from a terminal
(`--dry-run` shows the proposal and changes nothing; `--bump` overrides the level). From a
clean `main`, up to date with GitHub, and a public repository: a release of a private one
reaches nobody, as the download and the plugins' update check both need it public.

1. Claude reads the commits and the diff since the last `v*` tag and picks the bump by
   `tools/release-scale.md` (written for guitarists: a saved project that sounds different
   is breaking, a minor bump while on 0.x), and writes the notes.
2. The script sets the version in `CMakeLists.txt` (`project(PedalLab VERSION ...)`, what About
   shows and the update check compares with the latest release's tag), commits, tags `v<version>`,
   pushes, creates a draft release with the notes and starts `.github/workflows/release.yml`.
3. The workflow builds every lab on every platform with `build.yml` at the tag, its tests
   included, adds `PedalLab-<version>-<system>.zip`, `PedalLab-<version>-Windows-Setup.exe` and
   `PedalLab-<version>-macOS.pkg` to the release and publishes it. Until then the previous
   release stays the latest. A failed run can be repeated from the Actions tab with the tag.
4. The installers (`tools/installer/`) are unsigned: Windows' SmartScreen and macOS's Gatekeeper
   ask once before they run. Their IDs (the `AppId` in `windows.iss`, the package identifiers
   in `macos.sh`) are how an install is upgraded: never change them.

## Adding a wah model

1. **SPICE.** Write `reference/spice/<id>.lib` with `.subckt <id> in out vcc params: Pot=0.5`
   (copy `gcb95.lib`: original designators in comments, the source in the header).
   Put new transistor types in both `core/spice/transistors.lib` and `transistors_em.lib`,
   and in `core/dsp/Transistors.h`.
   Add the model to `WAHS` in `reference/wahs.py`.
2. **Sweep.** `uv run plugins/wahlab/reference/run_sweep.py <id>`. Check the curves against the
   published sweep range for that pedal. The run prints the model's `peakHz` table.
3. **C++.** Copy `dsp/models/GCB95.cpp` to `dsp/models/<Name>.cpp`: same netlist,
   `addPot` with end B where the SPICE `Pot` fraction goes, the taper and travel, and
   the `peakHz` table. Values that are estimates can go in `parts` (read by `build`
   from its `parts` argument; each with a `key` of its own): the Guts panel then offers them
   for dialing in. Declare it in `Models.h`, add it to the list in `Models.cpp` and to
   `wahdsp` in `CMakeLists.txt`.
4. **Validate.** Build, then `uv run plugins/wahlab/reference/compare.py <id>`. Commit `reference/out/<id>/`.
   Run `build/tools/wahtool loudness` and set the model's `levelTrimDb` to the trim it prints.
5. **Plugin.** Nothing to do: the model menu lists `models::all()`, and the plugin
   saves the choice by id. `build/tools/wahplugintest` checks every model through the
   VST3 against the engine; `build/tools/waheditorshot <dir>` shows the editor with it.

The `id` is permanent: it is stored in users' projects. Never rename or reuse one.

## FuzzLab

FuzzLab (`plugins/fuzzlab/`) is built like WahLab: a fuzz engine with no framework
dependencies (library `fuzzdsp`), a file per circuit, a SPICE subcircuit for each model, and a
JUCE plugin around it, on the same shared code (`core/plugin/`).

```
plugins/fuzzlab/
  dsp/FuzzModel.h       what a fuzz model is: id, knobs (pot, taper), part values, netlist function
  dsp/Fuzz.*            runs any model: guitar (with its volume knob) or line -> model -> amp input
  dsp/models/           a file per circuit (FuzzFace.cpp: silicon and germanium), and the list of
                        all models (Models.cpp)
  plugin/               JUCE plugin: processor (core's ModelLab, with the guitar's volume and a
                        DC blocker), parameters, the factory presets, the editor (its knobs and
                        display, the gear's settings and the Guts panel, core's PartsPanel)
  tools/fuzztool.cpp    offline engine checks and renders, used by compare.py
  tools/plugintest.cpp  loads the built VST3 or LV2 like a DAW and checks it (build/tools/fuzzplugintest)
  reference/fuzzes.py   the models that have a SPICE reference (Python side of dsp/models/)
  reference/spice/      each model's circuit as a SPICE subcircuit
  reference/compare.py  engine vs SPICE, time domain -> out/<id>/validation.txt
```

A model's knobs are in a fixed order by role, so the plugin's parameters keep their meaning
across models: the output level (Volume, Level), the gain (Fuzz, Attack, Sustain), the tone.
Each is a pot with a taper (`core/dsp/Pot.h`, `kLinear` or `kAudio`); its SPICE subcircuit
takes the pots' positions t as parameters, in the same order. The guitar's volume knob is
part of the source: a 250k (single coil) or 500k (humbucker) audio pot between the pickup
and the cable. A fuzz's low input impedance against that pot is what cleans the sound up
when the guitar is turned down.

The models' levels are matched with `fuzztool loudness` (`FuzzModel::levelTrimDb`), the same
riff as the other labs' but played as a 48 kHz recording through the plugin's 4x
oversampling: a fuzz turns what a riff holds above 20 kHz into audible distortion.

```sh
build/tools/fuzztool models                                  # ids and knobs
build/tools/fuzztool tran single 96000 1,1,0.1 220 0.1 0.3 out.csv    # Volume, Fuzz, guitar volume as pot positions
build/tools/fuzztool render di.wav out.wav single 0.7,1 0.5  # a DI recording, knobs as rotations, guitar volume 5
uv run --with numpy --with matplotlib plugins/fuzzlab/reference/compare.py [id ...]
```

Status (`reference/out/<id>/validation.txt`, 96 kHz, from 3 mV to 1 V in, at each knob's
range and with the guitar volume at 10 and 5):

| Model | Worst RMS error | Notes |
|---|---|---|
| Si Face | 1.6 % | harmonics within 0.1 dB |
| Ge Face | 13 % | edge timing: from a line source it squares up even at 3 mV, with very steep edges; H1 within 0.3 dB |
| Range 66 | 0.4 % | |
| Bender II | 5.7 % | edge timing; harmonics within 0.8 dB |
| Muff 77 | 4.2 % | odd harmonics within 0.1 dB where it clips; the even ones, from small asymmetries 27 dB or more below the fundamental, differ by up to 13 dB |
| Octavia | 1.9 % (1 V at 1 kHz; the rest within 1.4 %) | harmonics within 0.2 dB |

Errors come from the clipping edges' timing: the overlaid waveforms
(`dsp_vs_spice_transient.png`) differ only where an edge falls between two samples.

The germanium transistors have no maker's SPICE models. The OC44 (Range 66) is measured
(Holmes et al., DAFx-17). The NKT275 (Ge Face) is the OC44's curves with the gain and
leakage of a pair selected the way R.G. Keen describes; the OC75 (Bender II) is fitted to an
original unit's DC voltages. `core/spice/transistors.lib` says how each was made and what it
was checked against.

Germanium transistors are slow: an OC75's gain falls from about 1 MHz, well inside what a
fuzz's clipping edges contain, and that softens the edges. The engine holds each transistor's
stored charge (`NpnParams` Tf, Tr, Cje, Cjc: SPICE's Gummel-Poon charges with flat junction
capacitance) and integrates it with BDF2, which damps where the trapezoidal rule would ring at
Nyquist. The germanium cards set Tf from the part's fT and Cjc from its data sheet; the silicon
ones leave both out (their fT is over 100 MHz).

The Octavia's transformer is `DKCircuit::addTransformer`: an ideal transformer (a row per
secondary winding in the system, no power lost), with the magnetizing inductance and the
windings' resistances added as ordinary parts. `reference/spice/octavia.lib` builds the same
from E and F sources. Neither has core saturation or leakage inductance. Its rectifier has
no output capacitor, so the plugin takes DC off the circuit's output (5 Hz, as an amp's
coupling capacitors would).

Each model offers part values in the plugin's **Guts** (the gear, "Guts..."), for
dialing it in by ear: transistor gain, leakage (Icbo) and fT, and the resistors builders
select on test (`FuzzModel::parts`; the helpers `withGain`, `withLeakage`, `withFt` and
`withKnee` are in `Transistors.h`, and `germanium()` in `FuzzModel.h` sets a transistor's gain,
leakage and fT from its parts). It shows the bias the values give (`FuzzCircuit::probes`, the
voltages a builder measures), rebuilds the circuit when a slider stops, and saves the values
with the project, per model. Copy puts them on the clipboard.

Adding a fuzz model follows "Adding a wah model": `reference/spice/<id>.lib` with
`.subckt <id> in out vcc params: <knobs>`, the model in `FUZZES` (`reference/fuzzes.py`)
with its validation cases in `compare.py`, then `dsp/models/<Name>.cpp` (with its `parts`
and bias `probes`), `Models.h`, `Models.cpp` and `fuzzdsp` in `CMakeLists.txt`.

## PhaseLab

PhaseLab (`plugins/phaselab/`) is built like FuzzLab: a phaser engine with no framework
dependencies (library `phasedsp`), a file per circuit, SPICE subcircuits for each model, and a
JUCE plugin around it, on the same shared code.

```
plugins/phaselab/
  dsp/PhaseModel.h      what a phaser model is: two netlist functions (the audio path and its
                        LFO), knobs, the Mode switch, part values, bias probes
  dsp/Phaser.*          runs any model: guitar or line -> audio circuits -> amp input, swept by
                        the LFO circuit: control nodes held at its outputs, photocells lit by
                        its lamp or a vactrol's LED, or OTAs biased by its current
  dsp/models/           a file per circuit (Phase90.cpp, Phase45.cpp, UniVibe.cpp,
                        SmallStone.cpp, Tremulator.cpp), and the list of all models (Models.cpp)
  plugin/               JUCE plugin: processor (core's ModelLab, with the Mode switch), the
                        sweep meter the display shows (SweepMeter.*), parameters, the editor
                        (its knobs, the Mode names, the display)
  tools/phasetool.cpp   offline engine checks and renders, used by compare.py
  tools/plugintest.cpp  loads the built VST3 or LV2 like a DAW and checks it (build/tools/phaseplugintest)
  reference/phasers.py  the models that have a SPICE reference (Python side of dsp/models/)
  reference/spice/      each model's audio path and LFO (and lamp-lit LDRs, a vactrol's cell, or
                        OTA bias pins) as SPICE subcircuits
  reference/compare.py  engine vs SPICE: responses, transients, the LFO -> out/<id>/validation.txt
```

A model is an audio path and an LFO. The audio path takes the guitar and gives the output; the
LFO is a circuit of its own, which sweeps it one of four ways, every sample. Its output voltages
hold the audio path's control nodes (the Phase 90's JFET gates) through voltage sources; or its
lamp lights the audio path's photocells (the Uni-Vibe's four LDRs, `core/dsp/Optics.h`): Phaser
heats the filament with the current the LFO circuit gives it, and each cell's conductance
follows the light, a linear port that changes at no matrix update (`DKCircuit::addConductance`);
or its LED lights a vactrol's cell (the Tremulator's VTL5C1, `LfoCircuit::led`): Phaser reads the
LED's current from the voltage across a resistor in series with it, and the cell's conductance
follows that current, again a linear port; or its current biases the audio path's OTAs (the
Small Stone's four CA3094s): the LFO circuit
ends in a copy of their bias pins, which carry its current, and Phaser shares that current
equally among the audio path's OTAs (`DKCircuit::setOtaBias`), again at no matrix update.
Nothing flows back, as gates draw no current, light is the cells' only link and the bias pins'
copy draws what the real ones would, so the two are solved apart: the LFO's few nodes cost
little beside the audio path. Both run at the circuit's
rate, the LFO first. A lower rate for the LFO would save little (it was a seventh of the
Uni-Vibe's CPU when that was looked at), and the Phase 90's op-amp settles its fast feedback (C8) within a few samples
at the audio rate, where a lower rate would leave it ringing at Nyquist.

The audio path may itself be a chain of circuits, run in order (`AudioPath::split`): the Newton
solve grows with the cube of the nonlinear ports, and the Uni-Vibe's ten transistors in one
circuit cost half as much again as in two. A split ends a circuit at a node and starts the next with a source
holding that node's voltage; the earlier circuit gets a copy of what the rest would draw there.
Where to split matters. The Uni-Vibe's stage inputs are Darlington bases, whose current is
mostly the first transistor's leakage (exponential in its voltage), and the LDRs and small
coupling capacitors leave most of them at megohms: there the current's distortion is part of
the sound, and splitting at every stage put the engine 8 % RMS off SPICE. It is split once, at
the second Darlington's base, which C9 (220n) drives from a 4.7k collector. One coupling runs
back along the path: the mixer draws its dry branch from Q3's emitter, and so moves Q3's
collector, which drives the first stage. The first circuit has a copy of the mixer, fed the wet
signal as the last circuit gave it a sample before, extrapolated (`AudioPath::later`); the
mixer node itself returned, or a plain delay, erred more (0.16 dB at 10 kHz). Split so, the
engine is within 0.1 dB and 0.1 % RMS of the whole circuit, at two thirds of its CPU.

The Small Stone's audio path is one circuit: COLOR feeds the last stage back to the preamp's
input with a loop gain near 1, where a sample's delay in the loop moves the peaks between the
notches. With each CA3094's Darlington as two transistors it cost twice as much. In a stage
the Darlington's collectors are at the supply, so only its base-emitter law matters: one
transistor fitted to the pair (the engine's equations for two 2N3904s and the chip's 47k)
matches its voltage within 0.3 mV and its base current within 0.5 nA over the stages'
currents, at half the cost. The base current matters: it is mostly the first transistor's
leakage, which offsets each OTA's input and so makes the even harmonics (without it H2 was
up to 7 dB low). The LFO's Darlington keeps both transistors, as the comparator senses the
second one's collector current. The SPICE reference has the pairs everywhere, so the
validation measures the fit's error too.

An oscillator's DC operating point is its unstable middle, where it would stay forever. The
LFO circuit has a "kick" source in its loop (`LfoCircuit::kick`), 1 V for the first sample and
0 after, which starts it the same way every time: SPICE starts it with the same source, so the
two match sample for sample.

The knobs are in a fixed order by role, so the parameters keep their meaning across models:
SPEED, then DEPTH (the Uni-Vibe's Intensity). The Mode switch is a parameter too, up or down;
in the circuit it is a variable resistor (`AudioPath::addMode`), changed by one matrix
update, and a pole in the LFO is another (`LfoCircuit::contacts`: the Small Stone's COLOR
moves its comparator's thresholds). The Phase 90's SPEED is a 500k reverse-audio ("C") pot, `kReverseAudio` in
`core/dsp/Pot.h`: the audio taper turned the other way.

The OTA (`DKCircuit::addOta`) is the CA3080's law: i = gain Iabc tanh(v / 2Vt) into its
output, v its differential input, which draws no current. Its bias pin is a diode to ground,
whose current is Iabc (the LFO's CA3094, biased by RATE); without the pin, Iabc is set from
outside (`setOtaBias`: the stages, biased by the LFO). Its port is the first whose current
does not flow between the nodes whose voltage it is: it senses the inputs and drives the
output (`currentA` and `currentB` against `portA` and `portB`). Newton's step on the inputs
is held to 4 Vt, where the tanh has flattened: an OTA open loop at the DC operating point
would otherwise throw its output to tens of volts.

When Newton does not converge in a sample, the solution has folded over: a latch flips (the
Small Stone's comparator, at each end of its sweep), the state it was in is gone, and the
circuit jumps to the other within the sample. `DKCircuit::solveFlip` finds where it lands. A
latch flips between the same two states, so it first runs Newton from the last sample's
solution plus each of the last two jumps it made. Where neither converges, it follows the
jump in pseudo-time: a conductance across every junction pulls it toward its voltage at the
last pseudo-step, as a capacitance would, halved after each pseudo-step that solves and four
times as strong after one that fails, until a step hardly moves and Newton converges alone
(pseudo-transient continuation). Gmin stepping (`DKCircuit::solveShunted`: from 10 mS down a
decade at a time, pulling toward 0 V), which the DC operating point still uses, ended on the
fold: at the bottom of the Small Stone's sweep it failed and left its LFO on an unconverged
state for up to a dozen samples at about 160 iterations each, its slowest block 2.4 times its
real-time budget (2.9 at High), and the LFO 0.13 % slow against SPICE at Rate 10. Now each end
of the sweep falls back in one sample: 60 to 80 iterations with a jump it remembers, 300 to
400 the first time each way; the slowest block is 0.66 of the budget (1.1 at High, as the
Uni-Vibe's), and the rate within 0.02 %. Where Newton converges, which is every sample but
those, nothing changes: every other model's output is the same to the bit.

A vactrol's cell (`VactrolCell`, `core/dsp/Optics.h`) is a conductance g that the LED's light
frees and recombination takes back, alone and in pairs: dg/dt = G - g/tau - beta g^2, with
G = sens (I / 1 mA)^m. The pairs make it bend: steady, R ~ I^-m in dim light and I^-m/2 in
bright, which is the data sheet's curve. A bright cell lets go fast at first, and the cell
lights up faster in more light. Its constants are fitted to the VTL5C1's data sheet
(docs/models.md, Tremulator). A real cell's traps, which hold back a cell lit from the dark,
are left out here (the Diamond's VTL5C3 has them, CompLab): the Tremulator ramps its LED over about 20 ms and more, where the cell's lag
in dim light is what counts, and the model's turn-offs are within 20 %.

An op-amp with positive feedback (the Tremulator's comparator, IC2A) is a latch: about its
flip three outputs solve the circuit, both rails and the unstable middle, and with no state in
the op-amp the solver may stop on any of them, or fail to. In the engine it took a hundred
iterations and more at each flip and stopped on wild points (the comparator's output at -53 V
and +106 V), and the period wandered from 51 to 65 ms. `addOpAmp` takes a gain-bandwidth for
it: a capacitor at its clamp, so the output is a state that swings across the flip in a few
samples, one solution in each (`opampbw` in `core/spice/opamps.lib`, the same). The
Tremulator's comparator has 100 kHz, a tenth of the LF442's: it flips in about 0.1 ms, and the
period holds within 0.1 ms.

The DC operating point ramps the sources (`DKCircuit::solveDc`). A latch can fail there too:
at a twentieth of the supply its op-amps' clamps, which are fixed voltages, hold every output
at a rail, and the steps find no way between them. Where a step fails, the solver tries all
the sources at once from zero, which finds the Tremulator's LFO's point in 53 iterations
(ngspice's within 0.1 mV). Where the steps succeed, as they did for every earlier model,
nothing changes.

The JFET is Shichman-Hodges, as SPICE's level 1 (`DKCircuit::addNjf`): a square law above
pinch-off, channel-length modulation, the drain and source swapping when the drain goes below
the source, and the gate's two junctions as diodes. Its two ports are gate-source and
gate-drain, after the BJTs' in the solver's nonlinear ports. Against ngspice's own JFET (DC
sweeps from cut-off to a forward-biased gate, -3 to 3 V on the drain) it is within 1e-4.

```sh
build/tools/phasetool models                                  # ids, knobs, Mode names
build/tools/phasetool lfo 96000 0.5 20 lfo.csv                # the LFO alone: rate and swing
build/tools/phasetool --model smallstone lfo 96000 0.5 20 lfo.csv 1   # with the Mode switch down
build/tools/phasetool response 96000 0 2.6 resp.csv           # Script, gates held at 2.6 V: the notches
build/tools/phasetool render di.wav out.wav single 0.5,1 0    # a DI recording, Speed and Depth, Script
build/tools/phasetool --model phase45 --part 0=80e3 lfo 96000 0.5 20 lfo.csv   # a part changed (Guts row 0)
build/tools/phasetool --model tremulator --knobs 0.5,1 response 96000 0 7300 r.csv   # knobs set (Speed, Depth)
build/tools/phasetool loudness                                # every model's level, and its trim
uv run --with numpy --with matplotlib plugins/phaselab/reference/compare.py [id ...]
```

Status (`reference/out/<id>/validation.txt`, 96 kHz):

| Model | Response | Time domain | LFO |
|---|---|---|---|
| Phase 90 | notches within 1 % to 5 kHz, gain within 0.6 dB to 2.65 V on the gates | 0.6 % RMS, harmonics within 0.2 dB | rate 0.00 %, swing within 0.1 mV |
| Phase 45 | notch within 2 % (the frequency grids' step), gain within 0.5 dB | 0.2 % RMS, harmonics within 0.1 dB | rate 0.01 %, swing within 0.1 mV |
| Uni-Vibe | gain within 0.11 dB, but on a 7.8 kHz notch's slope (1 dB: the warping below) | 0.11 % RMS, harmonics within 0.3 dB | rate 0.00 %, lamp current within 0.01 mA, LDRs within 0.02 % |
| Small Stone | gain within 0.2 dB with the notches to 2 kHz, 1.4 dB on the slope of a 6 kHz notch (the warping below) | 0.46 % RMS, harmonics within 0.5 dB above -100 dBV | rate 0.01 % (0.13 % at 20 Hz), bias extremes within 1 % |
| Tremulator | gain within 0.001 dB, the cell held from 300 ohm to 30M | 0.01 % RMS, harmonics within 0.1 dB above -140 dBV | rate 0.01 %, LED current within 0.01 mA, cell extremes within 0.02 % |

The response holds the gates at five voltages across the sweep (the Uni-Vibe's LDRs at six
resistances, the Small Stone's bias at six currents, the Tremulator's cell at seven resistances
with DEPTH at 7) and compares the engine's impulse response with SPICE's AC analysis. The impulse
response is the run with the impulse less the same run without it: a circuit still settles from
its operating point by microvolts for seconds (the Uni-Vibe's input coupling, 1u into 1.2M),
which divided by the 1 mV impulse would be a millivolt tail. Above 5 kHz the engine's notches sit lower, by the
trapezoidal rule's frequency warping at 96 kHz (3 % at 8 kHz, a quarter of that at 192 kHz):
the gain error is where the response is steepest. The LFO only reaches 2.82 V, where the upper
notch is at about 5 kHz, so the warping shows only on the checks above its swing. ngspice can
miss the Phase 90's operating point near pinch-off: compare.py rejects a run that fell back to
its pseudo-transient start, which can stop at another point.

CPU at 96 kHz, per channel (a mono source on a stereo track runs one engine): the Phase 90
about 3.5 % of one core, over 15 nonlinear ports (four JFETs, the mixer transistor and the five
op-amps' output clamps); the Phase 45 about 2 %; the Uni-Vibe about 8 %, in two
circuits; the Small Stone about 6 %, in one; the Tremulator about 1.7 %. The
solver leaves a port out of a Newton step's elimination while its current does not move with
its voltage (`DKCircuit::newtonSolve`): an op-amp's clamp between its rails, a junction biased
off. Its step then follows from the others', and the residual still has every current, so
the solution is the same. A clamp is between its rails nearly always: that took a third off
the Phase 90 and a quarter off the Bad Horsie 2, and the SPICE reports did not change. Where a
port drops out the renders differ in a float's last bit (the Octavia's rectifier diodes).

In a circuit of 10 nonlinear ports or more and no tubes (the Phase 90's, the Uni-Vibe's two, the
Small Stone's audio and LFO circuits, the Big Muff's), building and factoring the Newton step's
matrix is most of a sample's cost, and the matrix hardly moves from one sample to the next. So
`DKCircuit::process` first runs the chord method (`chordSolve`): Newton steps with the last
matrix the solver factored, each a back substitution. They converge linearly, not
quadratically, so they take more steps, but cheap ones; where a step is more than 0.3 of the
last, or 8 do not converge, Newton takes over from the same prediction and its matrix is kept
for the next samples. Both stop at the same 1 uV. That took 31 to 46 % off the Phase 90's,
the Uni-Vibe's and the Small Stone's instructions (17 to 35 % off their busiest blocks) and 7
to 12 % off the Big Muff's. Their output moves within the solver's tolerance: -102 to -113 dB
against the full Newton's on a riff, and the Small Stone's free-running LFO 0.0014 % fast
(1.6 ms ahead after two minutes). In a smaller circuit the currents are most of the cost and
the extra steps cost more than they save (up to a quarter more on the wahs and the Fuzz Faces),
so its output is the same to the bit. So they do in a circuit with tubes, of any size, which
takes Newton's step another way (see SpringLab).

The solver keeps its matrices by input: a row for each state, source and port current, with what
it does to every output. A product then adds up whole rows, 32 sums side by side where the CPU has
AVX2 and 16 elsewhere (`sumRows` in `core/dsp/Dense.h`); an elimination tries the last
one's pivots before it searches for its own (`eliminate`). That took 8 to 22 % off every model's
instructions, with the output the same to the bit: every sum is still added in the same order,
which is to be kept when changing them.

A chord step takes the kept matrix from `ChordFactors` (`core/dsp/Dense.h`), which has its elements
in the order that the step reads them, without those that are 0. On Apple Silicon and in builds
that fuse products into sums it goes through the matrix itself (`kChordFactors`): another loop would
round differently there.

From the third sample on that a kept matrix is used for, a chord step takes the matrix's inverse
(`invertKept`): one product with the residual, where the substitutions find each element from the one
before. It rounds differently, and the chord steps stop at 1 uV, not at the solution. So the output moves,
by -120 dB at most against the substitutions' (the Small Stone; the Uni-Vibe -128 dB, the other circuits
below -230 dB).

Most divisions that a step waits for are by a number known beforehand: a kept pivot, a junction's
N Vt, a transistor's current gain and Early voltage. On Linux and Intel Macs, where the CPU has fused multiply-adds,
`over` and `quotient` (`core/dsp/Divisor.h`) give the division's own bits for a product and a fused
multiply-add. Its header says why that is exact. A step divides by the pivots it has only
just found in the same way, with the CPU's own division beside it as a check (`sooner`).

A circuit of up to 8 ports and no tubes (the wahs, the Fuzz Faces, the Octavia, the Squeezer)
solves nearly every Newton step by columns, each port a lane of the CPU's vectors
(`stepByColumns`): the same operations as by rows (`residual`, `stepMatrix`, `eliminate`,
`spreadStep`, `takeStep`) in the same order, on two ports at a time or, with AVX2, four. It takes the
live ports and the pivots of the last step (`StepOrder`), the lanes in the pivots' order. Where they
are not this step's any more, 0 to 4 steps in 100, it tries those of a few steps before
(`StepOrders`), and where none of them is this step's either, the step is solved by rows.
So a change to one of the two is a change to both. A step that a port's limit may change it finds,
but leaves to `takeStep`.

The devices' currents take an exponential for every junction, and their slopes a division of it.
`DKCircuit::deviceCurrents` works both out for all junctions before it goes through the devices,
from a list (`listJunctions`): on Linux, where the CPU has AVX2 and fused multiply-adds, four at a
time, with glibc's own `exp` done for four numbers side by side (`core/dsp/Exp.h`), elsewhere one
after the other with `std::exp`. The list ends with the junctions that are mostly biased off (the
transistors' collectors, the JFETs' gates), so that they share their fours, and four that are all
off take no exponential. The output is the same to the bit. That took 15 to 22 % off the
instructions of the circuits that run the chord method (the Phase 90, whose junctions are nearly
all JFET gates, 2 %) and 4 to 20 % off the wahs', the fuzzes' and the Squeezer's; the Phase 45 and
the Tremulator, with hardly a junction that conducts, take 3 % more.

A transistor's own equations are mostly sums and products, but they divide by its constants too,
and the CPU has one divider, which takes two numbers side by side in the time of one. So
two transistors go through the equations together (`bjtCurrents`). They are written once, for a number
that is a `double` or two of them (`core/dsp/Lanes.h`); `prepare` lays the constants and the charges
out by twos (`layOutBjts`). An odd transistor goes by itself, and on Windows, whose compiler has no
such numbers, each one does. In a build with GCC, on a CPU with AVX2, four go together, three too if
all of them leak or none does (the third is then there twice). The output is the same to the bit. That took 3 to 11 % off the
instructions of the circuits with two transistors or more. The Phase 90's four JFETs go together in the
same builds, in its chord steps only (`fourJfets`).

The Phase 45's gate networks (R17 and C5, R18 and C6) draw current from the LFO's line, which
the split between the two circuits would lose: its LFO circuit carries a copy of them, their
capacitors to the bias line, where they sit at the LFO's rates (their other side is the
stages' half drain voltage: the bias line plus a little of the signal). The audio circuit has
the real ones. The SPICE LFO subcircuit has the same copy, so the two compare like for like.

The models' levels are matched with `phasetool loudness` (`PhaseModel::levelTrimDb`): the
Phase 45 is trimmed to the Phase 90's two modes' mean.

Adding a phaser model follows "Adding a wah model": `reference/spice/<id>.lib` with an audio
subcircuit (`.subckt <id> in out vcc <controls> params: Mode=0`) and an LFO subcircuit
(`<id>_lfo <controls> vcc kick params: Speed=...`), or for a lamp and photocells, a vactrol, or
OTAs biased by the LFO, the three subcircuits `phasers.py` describes, the model in `PHASERS`
(`reference/phasers.py`, with its Mode positions) and its cases in `compare.py` (`RESPONSE`,
`TRANSIENT`), then `dsp/models/<Name>.cpp` (both build functions, its `parts` and bias
`probes`), `Models.h`, `Models.cpp` and `phasedsp` in `CMakeLists.txt`. Set `levelTrimDb` from
`phasetool loudness`. The MODEL knob's art has five detents: while PhaseLab has fewer models,
each takes the next one.

## CompLab

CompLab (`plugins/complab/`) is built like FuzzLab: a compressor engine with no framework
dependencies (library `compdsp`), a file per circuit, SPICE subcircuits for each model, and a
JUCE plugin around it, on the same shared code. It has no expression pedal.

```
plugins/complab/
  dsp/CompModel.h       what a compressor model is: a netlist function, knobs, part values, bias
                        probes, and its gain as a function of its control voltage
  dsp/Comp.*            runs any model: guitar or line -> circuit -> amp input; its gain reduction
  dsp/models/           a file per circuit (DynaComp.cpp has the Ross too, Squeezer.cpp, Diamond.cpp), and the
                        list of all models (Models.cpp)
  plugin/               JUCE plugin: processor (core's ModelLab, with the gain reduction),
                        parameters, the editor (its knobs, the display's GR row)
  tools/comptool.cpp    offline engine checks and renders, used by compare.py
  tools/plugintest.cpp  loads the built VST3 or LV2 like a DAW and checks it (build/tools/compplugintest)
  reference/comps.py    the models that have a SPICE reference (Python side of dsp/models/)
  reference/spice/      each model as a SPICE subcircuit
  reference/compare.py  engine vs SPICE: attack, release, the settled end -> out/<id>/validation.txt
```

The detector is part of the circuit: audio path and side chain are one netlist and one solve, so
the ripple of the control voltage, and the distortion it makes on low notes, is there by itself.

The GR row on the display is not measured from the levels. The circuit has a second output, the
voltage that sets the gain (C9 against ground on the Dyna and the Ross, the JFET's gate against
its source on the Squeezer; the photocell's conductance on the Diamond), and the model gives the gain at it (`CompModel::gain`); the
reduction is that against the gain at rest. It is worked out once a block.

The Diamond's vactrol sits inside the loop (`CompCircuit::optical`): after each sample the engine steps
the cell with the LED's current and gives the circuit the cell's conductance for the next one. The
cell moves in milliseconds, so the sample's delay does not show against SPICE, which has none. Its
charge traps (`VactrolParams::trapRate`) give a cell gone dark its slow tail; the Tremulator's has none.

Its LM358 swings to ground, so its clamp's low voltage is 0.65 V, where the other op-amps' is 2. That
showed a fault in the solver: a clamp's step goes through its voltage and back, which rounds,
and any difference counted as a limited step, so Newton could sit on the solution and never accept
it (13,000 iterations in a sample). Now only a difference above 1e-12 V counts (`kLimited`); every
other model's output is the same to the bit.

The branch from Q5's emitter to the OTA's bias pin hangs between junctions only. The
circuit matrix leaves the junctions out, so it had no path from that branch to ground: singular, or so nearly that rounding chose the answer. 1G to
ground, as SPICE's gmin, settles it (Rabc in `dynacomp.lib`, the same).

```sh
build/tools/comptool models                                   # ids and knobs
build/tools/comptool --model ross curve 0.5,0.6               # output and gain reduction by input level
build/tools/comptool --model ross times 0.5,0.6               # attack and release
build/tools/comptool render di.wav out.wav single 0.5,0.6     # a DI recording, Volume and Sustain
build/tools/comptool loudness                                 # every model's level, and its trim
uv run --with numpy --with matplotlib plugins/complab/reference/compare.py [id ...]
```

Status (`reference/out/<id>/validation.txt`, 96 kHz, from rest):

| Model | Whole run | Settled | Level over any 10 ms |
|---|---|---|---|
| Dyna Comp | 0.31 % RMS | 0.11 % | within 0.07 dB |
| Ross Comp | 0.32 % RMS | 0.09 % | within 0.25 dB |
| Squeezer | 1.35 % RMS | 0.06 % | within 0.25 dB |
| Diamond | 0.44 % RMS | 0.44 % | within 0.02 dB |

## SpringLab

SpringLab (`plugins/springlab/`) is built like FuzzLab: a reverb engine with no framework
dependencies (library `springdsp`), a file per circuit, SPICE subcircuits for each model, and a
JUCE plugin around it, on the same shared code. It has no expression pedal. What is new in it:
tubes, and a part that is not a circuit, the pan.

```
plugins/springlab/
  dsp/ReverbModel.h     what a reverb model is: a netlist function, knobs by role (dwell, mix,
                        tone), part values, bias probes, the pan's coils
  dsp/Tank.*            the pan: its springs as modes, between the current in its input coil and the
                        voltage in its output coil
  dsp/Reverb.*          runs any model: guitar or line -> circuit, the pan's coils in it and its
                        springs between them -> amp input
  dsp/models/           a file per circuit (Fender6G15.cpp, Princeton.cpp), and the list of all
                        models (Models.cpp)
  plugin/               JUCE plugin: processor (core's ModelLab), parameters, the editor (its
                        knobs, the display's PAN row, the CRASH footswitch)
  tools/springtool.cpp  offline engine checks and renders, used by compare.py
  tools/plugintest.cpp  loads the built VST3 or LV2 like a DAW and checks it (build/tools/springplugintest)
  reference/reverbs.py  the models that have a SPICE reference (Python side of dsp/models/)
  reference/spice/      each model as a SPICE subcircuit
  reference/compare.py  engine vs SPICE: the circuit with the pan's coils -> out/<id>/validation.txt
```

Tubes are a device of the solver (`DKCircuit::addTriode`, `addPentode`: Koren's models with the
grid's conduction; the sets are in `core/dsp/Tubes.h` and, the same, in `core/spice/tubes.lib`).
A tube's ports take their own step limit in Newton (`PortLimit::kPlate`); every model without
tubes gives the same output to the bit as before them.

CPU at 96 kHz, per channel, on the 2 LONG pan (`reverb::kDefaultPan`: where TANK starts, and what
the benchmark plays): Surf 61 about 8.4 % of one core, over 11 nonlinear ports (four triodes and
the 6K6, a pentode); Black 64 about 5.8 %, over 8 (four triodes). The pan is a seventh to a
fifth of their instructions, more or less by its springs: about 900 a sample for the 2 SHORT, 1,800 for
the 2 LONG, 2,400 for the 3 LONG.

A tube's currents cost more than a transistor's: an exp for the grid, and an exp, a logarithm
and a power for the plate. They are most of an iteration, so the chord method's extra iterations
cost more than its cheaper steps save, and a circuit with tubes takes Newton's own step every
time, solved for the currents instead of the voltages (`DKCircuit::stepByCurrents`). The step
moves the currents by di = J dv and the voltages by dv = F di - g, so (I - J F) di = -J g, over
the ports whose current moves with the voltages: where a slope, times the most a current does to
a voltage (the largest element of F), is above `kMoving`, a millionth of the step. That is
against F and not a number of siemens because at DC a node only capacitors hold is a teraohm from
ground, where a sample's F is megohms. The voltages' step is over every port whose voltage moves a
current, which in a tube is all of them; a grid's current moves only while the grid conducts. So
the 6G15 nearly always solves 6 unknowns of its 11 and the Princeton's reverb 4 of its 8. The
6G15 takes 3.5 iterations a sample where the chord method took 6.8, in a third fewer
instructions; the Princeton's reverb, too small for the chord method, the same 3.3 in a quarter
fewer. The solution is the same one. The Princeton's output moved in a double's last bits
(-244 dB at most); the 6G15's by what the chord method left, -164 to -173 dB on the circuit
alone: against a solve run to 1e-11 V it is now within -221 dB, and was within -164 dB. Through
the springs, whose modes are floats, either model's output moves by their rounding: -110 dB at
most.

Where 8 of the currents or fewer move, that step too is solved by columns (`stepByMoving` in
`core/dsp/Dense.h`), as a small circuit's is: each port that moves a lane of the CPU's vectors, the
same operations in the same order as by rows. The elimination is the same code (`Columns`), only the
matrix is another. A step with other ports or pivots than the last one solved by rows is solved by
rows: about 1 in 100. So here too a change to one of the two is a change to both.

`DKCircuit::currents` works the tubes out a stage at a time: every grid, then every plate's exp,
then its logarithm, then its power. A tube's calls wait for one another but not for another
tube's, so the CPU has a stage's calls under way together, where tube by tube it has one. Each
tube's operations and their order are its own, so the output is the same to the bit: that took a
fifth off both models' time, for the same instructions. A grid far below its cathode (`kGridOff`)
carries -Is to the last bit and takes no exp, and Wright's omega takes its series where the next
term is lost in rounding.

On Linux, where the CPU has AVX2 and fused multiply-adds and glibc's `log1p` is the one that
`Log1p.h` follows (an older glibc's is not: `hasLog1p4`), the triodes are taken by four
(`fourTriodes`), between two of the others' stages: each is a lane of the CPU's vectors, in the
library's functions too. `exp4`, `log1p4` and `pow4` are glibc's `exp`, `log1p` and `pow` done for
four numbers side by side (`core/dsp/Exp.h`, `Log1p.h`, `Pow.h`). Where fewer than four are left,
copies of the last one fill up. A pentode keeps calls of its own, and so does a grid that
conducts. The output is the same to the bit, for 19 % fewer instructions in the 6G15 and 28 % in
the Princeton's reverb. The triode's equations are in the code twice for it, so a change to one is
a change to both.

The tank's loop over the modes (`turnGroups` in `Tank.cpp`) tells its arrays apart with
`__restrict`, so the compiler runs four modes side by side without first checking, group after
group, that none overlaps another: half the tank's instructions, for the same output.

On an x86-64 CPU with AVX the loop runs as built a second time, for AVX (`turnGroupsAvx`;
`turnModes` chooses by what the CPU said as the plugin loaded): a group of eight modes is one
8-float operation where it was two of four, half the loop's instructions again. Each mode's
operations and their order are the same, so the output is the same to the bit. That is why it is
built for AVX alone and not for FMA: a fused multiply-add rounds once where the loop rounds
twice. The attribute and the builtin for it are GCC's and Clang's, so MSVC builds the plain loop
only, and the Windows plugins run that. The modes' arrays start on a cache line
(`Tank::Aligned`): of an array 16 bytes off, where the default allocator leaves about half of
them, every other group of eight lies across two lines, and each read or write of it is two
accesses for one.

The pan is in the loop, like the Diamond's vactrol: the coils are parts of the netlist, so the
driver sees the input coil's inductance and the recovery stage the output coil's. After each
sample the engine gives the tank the input coil's current and puts what the springs induce into
the output coil as a voltage source for the next one. The springs' shortest delay is 17 ms, so the
sample between does not show.

The tank (`Tank.cpp`, which says where each number comes from) is a sum of modes: a spring's
frequencies follow from its delay and its dispersion, their decay from the pan's decay time and
its treble loss. The modes run at 44 to 64 kHz whatever the circuit's rate (the springs carry
nothing above 5 kHz): the current is filtered down to it and the voltage back up, and the modes
make up for the filters' delay. `prepare()` works out every pan's modes, off the audio thread, so
TANK switches without allocating.

SPICE has no springs. The check against it is of the circuit alone, with the pan's coils in it and
its springs still, plus a sine induced in the output coil for the way back
(`Reverb::processCircuit`, `springtool tran ... emf`). The pans are checked against the published
impulse responses they were read from (`springtool ir`).

Knobs are by role, not by number: a model names the ones it has (the Princeton only Mix, as
Reverb), and the editor tapes the others over. MIX is the unit's own mix pot, inside the circuit.

```sh
build/tools/springtool models                                  # ids and knobs
build/tools/springtool pans                                    # the pans and their springs
build/tools/springtool --model reverb6g15 op                   # DC operating point
build/tools/springtool --model reverb6g15 levels 0.05          # into the pan and back, around 1 kHz
build/tools/springtool ir pan.wav 1                            # a pan's answer to a pulse
build/tools/springtool render di.wav out.wav single 0.5,0.5,0.5 1   # a DI recording, on the 2 LONG pan
build/tools/springtool loudness                                # every model's level, and its trim
uv run --with numpy --with matplotlib plugins/springlab/reference/compare.py [id ...]
```

Status (`reference/out/<id>/validation.txt`, 96 kHz, a sine from rest, against SPICE's AC RMS):

| Model | Output | Current into the pan | Worst case |
|---|---|---|---|
| Surf 61 | within 1.3 % | within 0.02 % | 5 kHz: 3.1 % in the current |
| Black 64 | within 0.25 % | within 0.24 % | far into clipping: 2.6 % in the output |

## EchoLab

EchoLab (`plugins/echolab/`) is built like FuzzLab: an echo engine with no framework dependencies
(library `echodsp`), a file per circuit, SPICE subcircuits for each model, and a JUCE plugin
around it, on the same shared code. It has no expression pedal. What is new in it: the
bucket-brigade delay chip and its compander, for the choruses and flangers to come, and a tape
between two heads, all in `core/dsp/`.

```
core/dsp/Bbd.h          the bucket-brigade chip: sampling, delay, output staircase, distortion; the
                        MN3005's numbers
core/dsp/Compander.h    half an NE570 or NE571: rectifier, averaging, gain cell, as netlist parts
core/dsp/Tape.h         tape from a record head to a play head: saturation, the losses of short waves,
                        an uneven speed, heads that move
plugins/echolab/
  dsp/EchoModel.h       what an echo model is: its circuits one after the other, knobs by role
                        (time, repeats, mix, gain, depth), the clock and the LFO or the tape's slide,
                        part values
  dsp/Echo.*            runs any model: guitar or line -> circuits and chips or tape -> amp input
  dsp/models/           a file per circuit (Dm2.cpp, MemoryMan.cpp, Echoplex.cpp), and the list of all
                        models (Models.cpp)
  plugin/               JUCE plugin: processor (core's ModelLab), parameters, the editor (its knobs,
                        the lamps, the display's TIME row), EchoMeter.h (what the lamps show)
  tools/echotool.cpp    offline engine checks and renders, used by compare.py
  tools/plugintest.cpp  loads the built VST3 or LV2 like a DAW and checks it (build/tools/echoplugintest)
  reference/echoes.py   the models that have a SPICE reference (Python side of dsp/models/)
  reference/spice/      each model as a SPICE subcircuit, and the compander
  reference/compare.py  engine vs SPICE: the circuit without the chips or the tape, and the LFO
                        -> out/<id>/validation.txt
```

A model is two or three netlists instead of one big one: a pedal like this has a dozen op-amps, and
an op-amp's output holds its voltage whatever hangs on it, so the circuit can be cut there
(`EchoPath::next`, `carry`). Not at every one: a netlist of op-amps alone costs the solver nearly as
much as one with a compander half or transistors, so the op-amps are solved along with those, what they
drive on a copy of their output (`copyOf`). The chip cuts it too: its input pin draws nothing and its output is a
voltage. A sample runs the netlists in order. What a chip gives out in a sample was decided when the
sample went in, thousands of clock periods ago, so the circuits after the chip can run before the one
that leads into it: the feedback around the pedal needs no delay of its own and no iteration.

The chip (`BucketBrigade`) runs at its own clock, 7 to 111 kHz here, whose edges fall between the
simulation's samples. It reads its input there off a cubic through four samples, and each step of
its output staircase is drawn as the integral of a cubic B-spline, so what the staircase holds
above half the simulation's rate does not fold back into the audio. The aliases that remain are the
chip's own. That costs four samples of delay in all, 0.04 ms.

The tape (`Tape`) keeps each sample at the place on it where the record head was at that moment, not in
a slot per sample. The play head reads what lies round it now, through one short filter along the
tape: the three losses of short waves (distance to the head, depth of the coating, the gap) and the
slope that makes a head's voltage, worked out together in closed form. So wow, flutter and a sliding
head bend the pitch by themselves, and nothing is interpolated twice. For the solver it is a chip: the
circuit ends at the record head's current and begins again at the play head's voltage, behind the
winding's own inductance and resistance.

The compander is a multiplier in the netlist, whose gain the engine sets after each sample from the
rectifier's average: a sample late, against an average of milliseconds. Over the first 5 ms of a note
out of silence that is the largest difference from SPICE, 1 to 4 % at the chip's input pin.

The Memory Man's LFO is a netlist of its own, stepped every 16th sample at 96 kHz (its triangle
runs at a few hertz), with the clock drawn straight between two steps.

The lamps are layers of the art, each lamp lit by itself at five brightnesses (`lamp_layer` in
`build_pedal.py`). The editor keeps only the light each adds to the dark photo, mixes two
brightnesses for one in between and lays the lamps over each other (`Lamp` in `core/plugin/Art.h`,
`PedalEditor::addLamp`). What they show is not measured in the line but worked out from what went
into it (`EchoMeter`): lamp k is as bright as the input was k delays ago, times `EchoModel::fade`
for every time round, which `echotool repeats` checks against the engine.

SPICE has no bucket brigade and no tape. The check against it is of everything else, with the chips'
outputs, or the play head's voltage, held at rest or given a sine (`Echo::holdChips`, `echotool tran ...
chips`). The chip is checked against its data sheet (`echotool chip`), the tape against the heads'
specifications (`echotool tape`), and the whole pedal against the Memory Man's calibration
sheet (`echotool response`).

```sh
build/tools/echotool models                                     # ids and knobs
build/tools/echotool --model dm2 op                             # DC operating point
build/tools/echotool chip                                       # the MN3005 against its data sheet
build/tools/echotool tape                                       # the tape against the heads' specifications
build/tools/echotool --model dm2 clock                          # the delay over TIME
build/tools/echotool --model memoryman response 0.3,0,1,0.1,0 0.1   # by frequency, into the chips and back
build/tools/echotool --model dm2 repeats 1200                   # how fast repeats fade, over REPEATS
build/tools/echotool render di.wav out.wav single 0.5,0.4,0.5   # a DI recording
build/tools/echotool loudness                                   # every model's level, and its trim
uv run --with numpy --with matplotlib plugins/echolab/reference/compare.py [id ...]
```

Status (`reference/out/<id>/validation.txt`, 96 kHz, a sine from rest, against SPICE's AC RMS):

| Model | Output | Into the chip or the tape | Worst case | LFO rate |
|---|---|---|---|---|
| Dark 81 | within 0.2 % | within 1.0 % | 4 kHz: 3.3 % into the chip | |
| Warble 78 | within 0.1 % | within 1.7 % | 3 kHz: 2.1 % into the chip | within 0.2 % |
| Tape 70 | within 0.1 % | within 0.2 % | 5 kHz: 1.2 % into the tape | |
