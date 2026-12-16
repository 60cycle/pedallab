# Refactoring findings: Claude Opus 5.5

Read on 2026-12-16 at `5f7590c` (main). Nothing in the code was changed.

Sizes: **S** under half a day, **M** a day or two, **L** several days. Any item that touches more than
one lab is checked the usual way: each lab's plugintest, editorshot pixel diffs and engine-tool output
against a build of main. A DSP change is also checked by hashing every model's bench output, which
must be bit for bit the same.

## The ten, in order

| # | Refactor | Risk | Size |
|---|---|---|---|
| 1 | [WahLab onto the shared processor and Guts storage](#1-wahlab-onto-the-shared-processor-and-guts-storage) | Medium-high | L |
| 2 | [One name for the Guts, and the saved key with it](#2-one-name-for-the-guts-and-the-saved-key-with-it) | Low | S |
| 3 | [The display and its controls, once in PedalEditor](#3-the-display-and-its-controls-once-in-pedaleditor) | Low-medium | M |
| 4 | [Model and engine boilerplate into core/dsp](#4-model-and-engine-boilerplate-into-coredsp) | Low (bit-identical) | S-M |
| 5 | [Shared plugintest scenarios](#5-shared-plugintest-scenarios) | Low | M |
| 6 | [Presets.cpp split by job](#6-presetscpp-split-by-job) | Low-medium | M |
| 7 | [TopBar.cpp split, and one callout-dialog base](#7-topbarcpp-split-and-one-callout-dialog-base) | Low | M |
| 8 | [Look owns every control's colours](#8-look-owns-every-controls-colours) | Low | S |
| 9 | [Dead code, and fallbacks for art that no longer exists](#9-dead-code-and-fallbacks-for-art-that-no-longer-exists) | Very low | S |
| 10 | [DKCircuit: the device physics apart from the solver](#10-dkcircuit-the-device-physics-apart-from-the-solver) | High | M-L |

On the three files named as oversized:

- **TopBar.cpp** should be split (#7). It holds five classes.
- **Presets.cpp** should be split (#6). It does four jobs.
- **DKCircuit.cpp** is one coherent job. Split out only its device physics, and only when the next
  device type comes (#10).

The largest file in the repo is in none of these: `core/assets/pedal/pedal.py`, at 1733 lines. It
is under [Also seen](#also-seen-not-in-the-ten), because any edit to it makes every lab's art stale.

---

### 1. WahLab onto the shared processor and Guts storage

**What.** `WahLabProcessor` (`plugins/wahlab/plugin/PluginProcessor.cpp`, 253 lines) copies
`ModelLab.h`'s lifecycle by hand:

- `prepareToPlay`, and the try-lock `processBlock`
- `configure()`, which builds the engines under `configLock`
- the Source/Quality listener, the async rebuild and `stateRestored`
- `modelFromState`, `labModels`, `selectModel`
- the ±8 V output clamp

`DevTuning` (`DevTuning.cpp`, 198 lines) redoes `PartTweaks`' job for the wah's part values: the
`"dev"` node per model, the 250 ms settle timer, clamping to min..max, `valuesIn`. On top of that it
adds the wah's own work: the pedal travel (taper, heel, toe) and the background measurement.
`DevPanel` builds its part rows with the same tooltip text as `PartsPanel`.

**Proposal.**
- Pull the lifecycle out of `ModelLab` into a non-template base that both use (say `CircuitLab`):
  prepare, lock, the configure skeleton, the async update, restore and bias.
- Keep `ModelLab`'s knob-by-role layer on top of that base.
- WahLab plugs its extras into the base: the pedal curve, the auto-wah, Q/Range/Contour smoothing,
  and the boost.
- `DevTuning` keeps only what is the wah's own (the travel and the measured peaks). Its part
  values go through a `PartTweaks`.

**Why.** The two copies have already drifted:

- **A likely bug (read, not reproduced).** After a project restore that comes before
  `prepareToPlay`, WahLab never updates its model. Its `handleAsyncUpdate` consumes
  `needsConfigure` and configures only when `hostRate > 0` (`PluginProcessor.cpp:52`). In the same
  case `ModelLab` falls back to `setActive(modelFromState())` (`ModelLab.h:224-230`). An editor
  opened in that window shows the model from before the restore until playback starts, and its
  Guts panel edits that old model.
- `handleAsyncUpdate` saves the pedal setup before configuring in `ModelLab`, and after
  configuring in WahLab.
- `DevTweaks::parts` starts as four literal NaNs (`DevTuning.h:24`). If `wah::kMaxParts` is raised,
  the new slots start at 0.0. That reads as "changed", and the value is clamped to the part's
  minimum.
- Every lifecycle fix has to be made twice. CompLab would become either a third copy or a
  `ModelLab` lab, depending on which one gets copied.

**Risk.** Medium-high. This is audio-thread code with locking and the wah's pedal smoothing. Check
wahtool output and plugintest against main: its MIDI, range and state round-trip sections, plus
identical bench hashes and editorshot.

**Size.** L. About 300 lines go: WahLabProcessor's lifecycle and the storage half of DevTuning. A
base class of about 150 lines is extracted from `ModelLab`.

---

### 2. One name for the Guts, and the saved key with it

**What.** One concept goes by three names:

- **Guts:** `GutsPanel`, `gutsValues`, and the word the UI uses.
- **Dev:** `DevTuning`, `DevPanel`, `DevTweaks`; the `"dev"` child in the state and in preset files;
  editorshot's `dev-<id>.png`; `devCheck` in the plugintests.
- **Parts:** `PartTweaks`, `PartsPanel`.

The `"dev"` identifier is defined four times (`LabProcessor.cpp:7`, `PartTweaks.cpp:4`,
`DevTuning.cpp:6`, `Presets.cpp:11`), and it is written as a string literal in all three
plugintests.

**Proposal.** Use Guts for the whole thing, including a `"guts"` key, and Parts for the part values.
Define one identifier in one header, which the tools include too.

**Why.** The key is saved in every project and every preset file. It costs nothing to change now,
before the first release. After that it is frozen for good, like a `PartSpec::key`.

**Risk.** Low, mechanical. States and presets saved during development lose their Guts values,
which the no-legacy rule allows.

**Size.** S. It goes well with #1, which touches the same files.

---

### 3. The display and its controls, once in PedalEditor

**What.**

- **FuzzLab's and PhaseLab's displays are one function written twice** (`paintDisplay` and
  `displayRows` in each `PluginEditor.cpp`): the same amber and dim, glass, title row, a middle
  row, IN and OUT meters, and reflection. The row maths differ only in whether a middle row is
  there.
- **WahLab's `Overlays.cpp` copies the title row.** Its `paintTopRow` is
  `PedalEditor::paintTitle` with other text sizes (22/30 against 24/32). Its `DisplayState` carries
  values the base already exposes: `showingValue`, `valueLabel`, the meters and `hover`.
- **There are three `DisplayRows` types:** `ui::DisplayRows`, `FuzzLabEditor::DisplayRows` and
  `PhaseLabEditor::DisplayRows`.
- **The slider on the display is set up by hand twice** (WahLab's Contour, FuzzLab's Tone):
  `setUpDisplaySlider`, the tooltip, the attachment, the double-click default and
  `addChildComponent`. WahLab hard-codes 0.5 as the default, where FuzzLab reads the parameter's.
- **So is the treadle** (WahLab's wah pedal, PhaseLab's speed pedal): `LinearVertical`, drag 260,
  the attachment and `setUpArtSlider`.
- **Smaller repeats in all three editors:** the `KnobArt` table type with the DRIVE, LEVEL and
  SOURCE entries, and the footswitch state polled in `update()`. FuzzLab and PhaseLab show the
  source by its short name; WahLab doesn't.

**Proposal.**
- `PedalEditor` paints the display's frame: glass, title, meters and reflection. The lab paints
  only its middle rows (a sweep, a slider, or both).
- Add `addDisplaySlider(paramId, tip)` and `addTreadle(layerId, paramId, tip)` beside `addKnob`.
- Show the source's short name in the base `controlMoved`.

**Why.** There are three ways to draw one display, and a change to the title or the meters lands in
one lab only. The text sizes have already drifted. With this in place, CompLab gets its display in a
few lines.

**Risk.** Low-medium, visual. Check with editorshot pixel diffs for all three labs. Known false
alarm: the decaying meters in the `-off` and Tremulator shots differ between runs of the same build.

**Size.** M. About 150 lines leave the lab editors and `Overlays.cpp`.

---

### 4. Model and engine boilerplate into core/dsp

**What.** `FuzzModel.h`, `PhaseModel.h` and `WahModel.h` repeat these pieces, as do the three
engines:

| Piece | Copies |
|---|---|
| `defaultParts()` and `numParts()`, identical | 3 |
| `KnobSpec` and `knobToPot` (Fuzz, Phase) | 2 |
| `Probe`, and `BiasPoint` | 2 each |
| The engine config `{source, diCompensation, parts}` (`FuzzConfig`, `PhaserConfig`, `WahConfig`) | 3 |
| The DI compensation (`useComp`, `comp.design`, `comp.process`) | 3 |
| "Start at the model's rotations unless positions were set" (`Fuzz.cpp:13`, `Phaser.cpp:123`) | 2 |

**Proposal.**
- Helpers over a `std::array<PartSpec, N>` in `Parts.h`.
- A templated `EngineConfig<PartValues>`.
- `KnobSpec`, `Probe` and `BiasPoint` in `core/dsp`.
- A small input stage (guitar plus DI compensation) in `Source.h`.

**Why.** `ModelLab` already relies on these by convention: `m.parts.data()`, `numParts()`,
`defaultParts()` and `e.bias()`. Putting them in core turns that convention into types, and the
next lab copies less.

**Risk.** Low, but it is DSP: every model's bench output must hash bit for bit the same, with
unchanged iteration counts.

**Size.** S-M.

---

### 5. Shared plugintest scenarios

**What.** FuzzLab's and PhaseLab's `plugintest.cpp` have byte-identical helpers (`withModel`,
`render`, `prepare`) and the same four sections:

1. robustness and CPU across sample rates and block sizes;
2. every model, chosen through the saved state, against its engine;
3. the Guts values round trip (`devCheck`);
4. the footswitch passing the dry signal.

WahLab's plugintest (542 lines) has its own versions of the same checks. `PluginTest.h` shares only
the host and state plumbing.

There is also a coverage gap. The expression pedal (`PedalSetup`, `PedalInput`) is core code, but
Learn, auto range and invert are tested only in WahLab's plugintest. PhaseLab's checks CC 11 only.

**Proposal.**
- Move the scenarios into `PluginTest.h`, each taking what is lab-specific: the models, an
  engine-tone function, the parameter names.
- Run the pedal-setup checks for every lab that has a pedal.

**Why.** Tests drift like code does. These are also the checks every cross-lab refactor in this list
relies on.

**Risk.** Low, test code. Keep the printed check lines the same so runs can be compared.

**Size.** M. About 250 lines go.

---

### 6. Presets.cpp split by job

**What.** `Presets.cpp` (495 lines) does four jobs:

- **The shared settings folder:** `makerFolder`, `makerSettings`.
- **The sound format:** `capture`, `apply`, `same`, `gutsOf`, `readXml`, `write`, `sixDigits`.
- **The library of presets:** `list`, `rescan`, `freeName`, `save`, `rename`, `remove`, import and
  export.
- **The A/B slots:** `slot`, `select`, `copyToOther`, `setPreset`.

`SupportAsk` and `PedalSetup` use `Presets` only to find the settings folder. `LabProcessor`
declares `friend class Presets` so that Presets can call its protected `stateRestored()`.

**Proposal.**
- `makerFolder` and `makerSettings` into a header of their own (say `Storage.h`).
- The sound format into `Sound.cpp`.
- The A/B slots into a class of their own.
- `LabProcessor` gets a public way to apply Guts values, replacing the `friend`.

**Why.** The library and the slots change for different reasons: a file feature in one case, A/B
behaviour in the other. Each is easier to test alone. The settings folder belongs to the whole
app, not to presets.

**Risk.** Low-medium. The preset file and state formats must stay byte-identical. Check with
plugintest's state round trips, editorshot's `shootPresets`, and an exported preset compared before
and after.

**Size.** M.

*Aside:* `Presets::slot()` captures the whole sound on every call, and `TopBar::update()` calls it
ten times a second. Worth a look while there, but it isn't a refactor in itself.

---

### 7. TopBar.cpp split, and one callout-dialog base

**What.** `TopBar.cpp` (719 lines) holds five classes plus the bar's menu actions:

- `PresetList`, the scrolling list (about 90 lines)
- `ConfirmCopy`
- the bar itself
- `SaveBox`
- `Toast`
- the menu actions: `showMenu`, `menuChosen`, import, export (about 140 lines)

`ConfirmCopy`, `SaveBox` and the settings callout repeat the same dialog boilerplate: a title label
(14 pt bold, `kText`), a dim line, Cancel and an amber OK at the bottom right, and dismissing through
`findParentComponentOfClass<CallOutBox>`, which appears five times.

Two smaller repeats, written twice each:

- The guard that ignores the click that just closed a popup for 400 ms (`TopBar.cpp:266`,
  `PedalEditor.cpp:388`).
- The styled scrolling `Viewport` (TopBar's `PresetList`, PedalEditor's `FitIn`).

**Proposal.**
- `PresetMenu.cpp` for the list and the actions.
- `Dialogs.cpp` with a `CalloutDialog` base (title, text, buttons, dismiss), used by `ConfirmCopy`
  and `SaveBox`.
- `Toast.h`.
- One helper for the 400 ms guard, and one for the scrolling viewport.

**Why.** Once the rest moves out, the bar itself (layout, hit areas, painting) is about 300 lines
and easy to read. New dialogs, whether CompLab's or the design system's next ones, start from the
base.

**Risk.** Low, mostly moves. Check editorshot's presets, A/B and blind-mode shots.

**Size.** M.

---

### 8. Look owns every control's colours

**What.** The design system's rule is that `ui::Look` styles JUCE's controls, and nothing is styled
one by one. These are still set by hand:

- Label text colours in `SaveBox`, `ConfirmCopy`, `Settings`, `ExpressionSettings` and `GutsPanel`.
- SaveBox's `TextEditor` background, text, outline and focused outline. It also repeats two colours
  `Look` already sets: highlight and caret (`TopBar.cpp:609-610` repeat `Look.cpp:24` and `:26`).
- The `ScrollBar` thumb in two viewports.

**Proposal.** Set the `TextEditor`, `Label` and `ScrollBar` colours in `Look`, and add a helper in
`Theme` for the two label styles every dialog uses (title and note).

**Why.** The light-grey-border bug of 2026-12-16 came from exactly this: a JUCE default leaking past
a control styled by hand.

**Risk.** Low. Check with editorshot diffs.

**Size.** S.

---

### 9. Dead code, and fallbacks for art that no longer exists

**What.**

- **Never called:** `DKCircuit::inductorNodes` and `numOutputs` (`DKCircuit.h:156`, `:172`), and
  `Phaser::lfoOutput` and `numControls` (`Phaser.h:82`, `:77`).
- **Fallbacks for art without `size` or `height_mm`:** in PedalEditor, a 3840 × 2576 default size,
  and 795 px for "older art" (`PedalEditor.cpp:82-83` and `:130`, `PedalEditor.h:160`). All three
  release manifests have both fields.
- **A per-lab copy:** `wahNames()` in WahLabEditor builds what `ModelLab::modelNames()` gives the
  other labs. It goes with #1.

**Why.** Under the no-legacy rule, fallbacks for formats nothing produces are dead weight. Dead
accessors read as a contract that nothing keeps.

**Risk.** Very low. The build catches any missed caller.

**Size.** S.

---

### 10. DKCircuit: the device physics apart from the solver

**What.** `DKCircuit.cpp` (988 lines) is one coherent job, the solver, and splitting it for size
alone buys little. What grows with each new part is the cost of adding a device type, which touches
about eight places:

- the device's struct and vector
- the `nv` count in `prepare()`
- the `firstXPort` chain
- `portA` and `portB`
- `blockStart` and `blockSize`
- `limitOf`
- a loop in `currents()`, which is 149 lines for seven device kinds
- the shunt condition

The dense solvers (`luDecompose`, `luSolve`, `smallSolve`, `solveOne`, `addProducts`) sit in the
same file.

**Proposal.**
- Each device's currents and limit in `Devices.h`/`.cpp`.
- A per-port table built by `prepare()` holding each port's nodes, block and limit. `blocks` and
  `limits` already work this way, and `portA`/`portB` would stop being if-chains.
- The dense routines beside `Mat` in `Dense.h`.
- Do it when the next device type arrives (CompLab's), not before.

**Why.** A new device becomes a local change, and the solver's loop becomes readable.

**Risk.** High. This is the hot loop, and the rule is bit-identical output. Moving functions between
files can change what the compiler inlines and which multiply-adds it fuses. Check every model's
bench output, hashed, against main; iteration and fallback counts must be identical, and
instruction counts no worse.

**Size.** M-L.

---

## Also seen, not in the ten

- **`core/assets/pedal/pedal.py` (1733 lines).** It covers materials, controls, the stage and the
  art export; `art()` alone is about 200 lines. Splitting it is sound, but every lab's manifest
  hashes `pedal.py`. Any edit, even a pure move, makes all three labs' art stale. That means either
  three release renders (hours each) or living with the CMake warning. Do it together with the next
  release render, such as the speed-pedal shadow fix in TODO.md.
- **The SPICE reference scripts repeat code, and one copy has drifted.**
  - The ngspice run with retries at looser tolerances is written three times. Only PhaseLab's
    rejects a run whose output says "source stepping failed". PhaseLab's comment explains why:
    ngspice's last-resort pseudo-transient can stop at the wrong operating point.
  - FuzzLab's and WahLab's loops check only the exit code, so they could accept such a run without
    notice. Their tolerances differ too.
  - `harmonics()` and the tool runner are also written three times.
  - A shared module in core would fix this, and it is easy to verify: the validation reports in
    `reference/out` are tracked, so regenerate them and diff.
- **The per-lab `CMakeLists.txt`** each repeat the engine library's boilerplate: the static library,
  `-Wall`, PIC and the tool target. A `pedallab_add_engine()` would sit next to `pedallab_add_lab()`.
- **`setupParameterIds()` is hand-written per lab:** the footswitch, plus the pedal setup where there
  is one. `ModelLab` knows both and could provide it.
