# Refactoring plan

PedalLab at `5f7590c` (2026-12-16). Every item was checked against the code at that revision.
Nothing was built or run.

**Size** is one engineer's time, including tests and review:
- **S:** up to half a day.
- **M:** 1–2 days.
- **L:** 3–5 days.

**Risk** is the chance that a regression gets through.

**The usual check** for any change that touches more than one lab:
- each lab's plugintest
- editorshot pixel diffs
- engine-tool output (wahtool, fuzztool, phasetool) against a build of main
- for a DSP change, also hashed bench output: it must be bit for bit the same, with the same
  iteration and fallback counts

Known false alarms:
- Shots with meters differ between runs: the IN/OUT peak ends in every PhaseLab shot, and the
  decaying ones (the phaser `-off` and Tremulator shots, tip-2).
- The blind shots (`blind.png`, `blind-reveal.png`) differ when the shuffle plays the other slot.
- plugintest's CPU % swings when renders share the cores.
- WahLab's LV2 plugintest: its 200 Hz level and "wah off is the dry signal" vary between runs.
  Once (refactor 2) the dry check failed at -5.67 dB, the wah's own level; ten reruns, on main and
  on the branch, passed.

## Checklist

Each step gets its own branch in a worktree. Run the usual check, merge, then tick it off. The
details are in the sections below.

**0. Setup**
- [ ] Build main once as the baseline: plugintest, editorshot shots, tool CSVs, bench hashes
- [ ] Decide what to do with the three original review files (keep or delete)

**1. [Fix first](#fix-first)** (one branch, one commit per fix)
- [x] WahLab: set the model on a restore that comes before prepareToPlay
- [x] WahLab: fall back to the model's own parts when there is no DC operating point
- [x] Process oversized LV2 blocks in pieces, and add a test that sends one
- [x] Tools: check every fopen, and parse `nocomp` properly
- [x] WahLab: give each parameter its unit in one place, then show units and the short source name
- [x] Model menu: use the editor's look, and add a shot of it
- [x] LV2: tell the host the pedal setup a new instance recalls (found by refactor 1's tests)

**2. [Refactors, in order](#refactors-in-order)** (one branch each)
- [x] 1. Shared plugintest scenarios, plus the missing tests (Guts values, pedal, state)
- [x] 1b. Learn: a test that reaches it (no host does; see refactor 1)
- [x] 2. WahLab onto the shared processor and Guts storage (3 PRs)
- [x] 3. One name and one key for the Guts (before the first release)
- [x] 4. Lab editor scaffolding into PedalEditor
- [x] 5. Model and engine boilerplate into core/dsp (bit-identical)
- [x] 6. Presets.cpp split by job
- [x] 7. TopBar.cpp split, shared dialogs, Look owns the colours
- [x] 8. Engine tools: one transient runner and argument parser
- [x] 9. SPICE scripts: one ngspice runner that rejects failed source stepping
- [x] 10. pedal.py split
- [ ] 10b. Re-render all three labs' release art and the WahLab preview (the split made them stale)
- [x] 11. DKCircuit: dense solvers into Dense.h
- [ ] 11b. DKCircuit's port table, with CompLab's first new device type

**3. [Cleanups](#cleanups)**
- [x] Remove dead DSP members, measure the bias once, use `kSpeed`
- [x] Remove the art fallbacks (795 px after the preview re-render), tidy UpdateCheck
- [x] Fix the build and bench nits, and the stale comments

**[Your call](#later-or-your-call), any time**
- [ ] `rangeMin`, FuzzLab loudness, lug nodes, one Cry Baby core, OpAmp π

## Fix first

These are small defects. None of them needs a refactor first.

| # | Defect | Size |
|---:|---|---|
| 1 | [WahLab keeps the old model after a restore that comes before prepareToPlay](#1-wahlab-keeps-the-old-model-after-an-early-restore) | S |
| 2 | [WahLab has no fallback when Guts values give no DC operating point](#2-wahlab-has-no-dc-fallback) | S |
| 3 | [An oversized LV2 block overruns the oversampling buffer](#3-oversized-lv2-blocks-overrun-the-oversampler) | S |
| 4 | [The engine tools crash on an unwritable path and take `nocomp` as a file name](#4-engine-tools-unchecked-fopen-and-nocomp) | S |
| 5 | [WahLab's display shows values without units, and SOURCE by its long name](#5-wahlabs-display-text) | S |
| 6 | [The model menu draws in JUCE's default look](#6-the-model-menus-look) | S |
| 7 | [LV2 hosts don't see the recalled pedal setup](#7-lv2-hosts-dont-see-the-recalled-pedal-setup) | S |

### 1. WahLab keeps the old model after an early restore

`WahLabProcessor::handleAsyncUpdate` (`plugins/wahlab/plugin/PluginProcessor.cpp:53`) clears
`needsConfigure` and configures only when `hostRate > 0`. Hosts often restore a project before
`prepareToPlay`. An editor opened in that window shows the old model. Its Guts panel then writes
tweaks under the old model's id, because `DevTuning::setTweaks` keys on `model_`.

**Fix:** do as `ModelLab` does (`core/plugin/ModelLab.h:226-229`). In the `else` branch, call
`setActiveModel(modelFromState())` and then `devTuning.refresh()`.

### 2. WahLab has no DC fallback

`Wah::prepare` calls `DKCircuit::prepare`, which throws "DC operating point did not converge"
(`core/dsp/DKCircuit.cpp:752`). `WahLabProcessor::configure` (`PluginProcessor.cpp:118-121`) has
no try/catch. An exception there would leave `prepareToPlay`, a timer or an async callback, and
end the host process.

**Fix:** catch it and rebuild with `m.defaultParts()`, as `ModelLab::configure` does
(`ModelLab.h:284-289`).

### 3. Oversized LV2 blocks overrun the oversampler

`makeOversampling` sizes JUCE's oversampler for the prepared block (`core/plugin/StereoCircuit.h:28`).
`StereoCircuit::up` then passes the whole host block through it. JUCE only `jassert`s the size, so
in a release build a larger block writes past the buffer (`juce_Oversampling.cpp:322-345`).
`Bypass::takeDry` and `AutoWah::ensureCapacity` already grow for this case; the oversampler does
not.

This happens only under LV2:
- JUCE 9.0.7's VST3 wrapper and the AU SDK reject such blocks before `processBlock`.
- The LV2 wrapper only `jassert`s (`juce_audio_plugin_client_LV2.cpp:631`).

**Fix:** when `numSamples > maxBlock`, process the block in `maxBlock` pieces. Read MIDI once, for
the first piece. Add a plugintest case that prepares 37 samples, processes 512, and compares the
output with an instance prepared for 512. Today no test sends a block larger than the one prepared.
After [refactor 2](#2-wahlab-onto-the-shared-processor-and-guts-storage) this is one `processBlock`,
not two.

### 4. Engine tools: unchecked fopen and nocomp

- **Unchecked `fopen`:** six calls, at `fuzztool.cpp:61`, `wahtool.cpp:86` and `:103`, and
  `phasetool.cpp:131`, `:183` and `:215`. If the output directory is missing,
  `fprintf(NULL, …)` crashes.
- **`nocomp`:** it is read as `argv[argc-1]` (`fuzztool.cpp:163`, `wahtool.cpp:273`,
  `phasetool.cpp:355`), and only `argc` is checked. So `tran … <secs> nocomp`, with the CSV path
  left off, writes a file named `nocomp`.
- **`wahtool response <src> <fs>`:** with the path left off, it silently prints the peak table
  instead (`wahtool.cpp:274` against `:278`).

Fix these as part of [refactor 8](#8-engine-tools-one-transient-runner-and-argument-parser), or on
their own.

### 5. WahLab's display text

WahLab has no `controlMoved` override, so the base prints `getCurrentValueAsText()`
(`core/plugin/PedalEditor.cpp:217-219`):
- Drive, Output and Boost show "6.0", where FuzzLab and PhaseLab show "6.0 dB".
- SOURCE shows "Vintage + single coil" instead of "SINGLE COIL".

**Fix the WahLab parameters' text first.** Range, Attack/Release and Rate set `.withLabel(...)`
and also put the unit in their text (`plugins/wahlab/plugin/Parameters.cpp:40-41, 61-62, 69-70`).
With `withUnit` as it stands, the display would show "st st", "ms ms" and "1.25 s ms". So:
1. Make each parameter carry its unit in one place only.
2. Then use the same `controlMoved` as FuzzLab and PhaseLab (see refactor 4).

### 6. The model menu's look

`PedalEditor::showModelMenu` (`PedalEditor.cpp:365-371`) sets no look and no parent component, so
JUCE draws the menu in its stock V4 colours (`juce_PopupMenu.cpp:1490-1501`). The preset menu sets
the look (`TopBar.cpp:347`). This comes from reading the code; editorshot has no shot of the model
menu.

**Fix:** `menu.setLookAndFeel(&look)`, and add a shot of the menu to editorshot.

### 7. LV2 hosts don't see the recalled pedal setup

`PedalSetup`'s constructor recalls `ExpressionPedal.settings` into the pedal's parameters
(`core/plugin/PedalSetup.cpp:30`). An LV2 host never hears of it:
- JUCE's LV2 wrapper reports only the changes made once it listens, after construction.
- JUCE's LV2 host fills its own copy of the parameters with the TTL defaults
  (`juce_LV2PluginFormatImpl.h:3078-3082`) and keeps them until the plugin reports a change.

The plugin plays with the recalled setup (its saved state has it), but the host shows the defaults.
VST3 is fine. plugintest catches it in WahLab and PhaseLab: "a new instance starts from the
remembered pedal setup".

**Fix:** the constructor still recalls the setup, so it holds from the start in every format. Under
LV2 the plugin then sets the recalled values again from the message thread, once the wrapper
listens, and the host hears of them with the audio. VST3 and AU hosts ask the plugin, so nothing
changes for them. Check: both LV2 plugintests pass.

**Since gone:** the pedal setup is now the project's only (one pedal may drive several tracks), so
nothing is recalled and there is no setup for a host to miss.

## Refactors, in order

| # | Refactor | Risk | Size |
|---:|---|---|---|
| 1 | [Shared plugintest scenarios](#1-shared-plugintest-scenarios) | Low | M |
| 2 | [WahLab onto the shared processor and Guts storage](#2-wahlab-onto-the-shared-processor-and-guts-storage) | Medium-high | L |
| 3 | [One name and one key for the Guts](#3-one-name-and-one-key-for-the-guts) | Low | S |
| 4 | [Lab editor scaffolding into PedalEditor](#4-lab-editor-scaffolding-into-pedaleditor) | Low-medium | M |
| 5 | [Model and engine boilerplate into core/dsp](#5-model-and-engine-boilerplate-into-coredsp) | Low (bit-identical) | M |
| 6 | [Presets.cpp split by job](#6-presetscpp-split-by-job) | Low-medium | M |
| 7 | [TopBar.cpp split, shared dialog pieces, Look owns the colours](#7-topbarcpp-split-shared-dialog-pieces-look-owns-the-colours) | Low | M–L |
| 8 | [Engine tools: one transient runner and argument parser](#8-engine-tools-one-transient-runner-and-argument-parser) | Low | S |
| 9 | [SPICE scripts: one ngspice runner and measurement module](#9-spice-scripts-one-ngspice-runner-and-measurement-module) | Low | M |
| 10 | [pedal.py split, then re-render](#10-pedalpy-split-then-re-render) | Low-medium (visual) | M + render time |
| 11 | [DKCircuit: dense solvers out now, a port table with the next device](#11-dkcircuit-dense-solvers-out-now-a-port-table-with-the-next-device) | High | M–L |

**Why this order:**
- **Tests come first.** Every later item is checked with them.
- **WahLab's processor comes second.** It is the largest source of drift between the labs, and
  fixes 1 and 2 came from it.
- **The Guts rename comes third.** It is cheap, and only free until the first release.
- **`pedal.py` can go anywhere in the order.** It touches no plugin code, and it ends with a
  re-render of all three labs.
- **DKCircuit comes last.** Its risk is the highest, and the payoff arrives when CompLab adds a
  device type.

### 1. Shared plugintest scenarios

**What.** Move these into `core/tools/PluginTest.h`:
- the helpers `withModel`, `render` and `prepare`, which are byte-identical in
  `plugins/fuzzlab/tools/plugintest.cpp:20-53` and `plugins/phaselab/tools/plugintest.cpp:21-54`
- the {44.1, 48, 96} kHz × {37, 512} robustness and CPU loop
- the bypass test and the Guts round trip

Each lab passes in its models, an engine-tone function and its parameter ids. These stay local:
- WahLab's dB input and first-block MIDI
- PhaseLab's LV2 warm-up and speed-pedal section
- each lab's durations

Keep the printed check lines the same, so that runs can be compared. In WahLab, replace the 23 raw
`setValueNotifyingHost` calls with `plugintest::set()`.

**Close these gaps while there:**
- **The Guts round trip** should check every saved value, as FuzzLab's does (`:161-166`). PhaseLab
  (`:231`) and WahLab (`:452`) check only that the model's node exists.
- **The expression pedal** needs tests in every lab that has one:
  - Learn (`startLearn`/`finishLearn`), which no lab tests yet
  - controller adoption, auto range, manual range and invert, which are tested in WahLab only
- **FuzzLab and PhaseLab** need a state save/restore round trip and an Output gain check.
- **The oversized-block case** from fix 3.
- **Two wrong comments.** Fix "// returns channel 0" in both copies: `render` returns the whole
  buffer. Move the comment at `PluginTest.h:75` to `checkEditor` (`:94`).

**Risk and check.** Low; this is test code. Show that the shared Guts check fails when one value
is missing. Run all three hosts against VST3 and LV2.

**Size.** M.

**Done.** The new checks found [fix 7](#7-lv2-hosts-dont-see-the-recalled-pedal-setup). No host
reaches Learn: it starts from the settings panel. So Learn came after, as 1b: the settings
folder moved out of Presets into `MakerFolder.h` (refactor 6's first step), and a core
`pedaltest` drives `PedalSetup` on a stand-in lab with the pedal's parameters. It checks:
- Learn from MIDI: the busiest controller, a sustain pedal and a slower one ignored, the range
  2 % in at each end, and how the pedal then reads
- a Learn that barely moved changes nothing, and Learn again finds another pedal
- Learn from the Expression parameter, then Invert, then Reset ending Learn
- the setup a new instance starts from after each
- a pedal that turns a knob (PhaseLab's Speed)

Taking out the margin fails 7 checks, and a Done that forgets to save fails 1. CI runs it on
every platform. Hashes, plugintests and shots are the same as main's.

### 2. WahLab onto the shared processor and Guts storage

**What.** Pull `ModelLab`'s lifecycle into a non-template base that both processors use:
- prepare and the try-lock `processBlock`
- the configure skeleton with its DC fallback
- the Source/Quality listener, the async update and restore
- model selection, the bias, and the ±8 V clamp

The base can also supply `setupParameterIds()`: the footswitch, plus the pedal setup's ids where
there is a pedal.

`ModelLab` keeps its knob-by-role layer. WahLab plugs into the base:
- its pedal curve and auto-wah
- Q/Range/Contour smoothing
- the boost

`DevTuning` keeps only the wah's own:
- the travel (taper, heel, toe)
- the background peak measurement
- the tuned-model handoff

Its part values go through `PartTweaks`, which already does the `"dev"` node per model, the 250 ms
settle, clamping and `valuesIn`.

**While there:**
- **Write only what changed.** `DevTuning::setTweaks` rewrites the whole node
  (`DevTuning.cpp:52`). Set only the changed property, as `PartTweaks` does.
- **Start every part as "not changed".** `DevTweaks::parts` starts as four literal NaNs
  (`DevTuning.h:24`). If `kMaxParts` is raised, the new slot starts at 0.0. That reads as
  "changed", and the part is clamped to its minimum.
- **Create the thread pool on first use.** Today `DevTuning`'s `juce::ThreadPool pool{1}`
  (`DevTuning.h:95`) starts an idle thread in every WahLab instance.
- **Save the pedal setup in one order.** Do it before configuring, as `ModelLab` does; WahLab does
  it after.

**Watch.** The two processors start the wah's pot differently:
- `Wah::prepare` restarts the pot at 0.5, and WahLab sets the controls after prepare
  (`Wah.cpp:42-43`, `PluginProcessor.cpp:119-120`).
- ModelLab starts the engine at the knobs before prepare.

Unifying this moves the DC start point for any model whose pot is DC-coupled. GCB95 and V847 are
AC-coupled. Check with bench hashes.

**Risk and check.** Medium-high: this is audio-thread code with locks and the wah's pedal
smoothing. Use the usual check, plus wahtool output and plugintest's MIDI, range and state sections
against main.

**Size.** L. It splits into three PRs:
1. Guts storage
2. The processor base
3. The panel rows (see 4)

**Done.** The base is `CircuitLab` (`core/plugin/CircuitLab.*`). Each lab still starts its engines
its own way, so the Watch above did not arise. Checked with a scratch host that hashes every
sample the plugin plays (each model at 44.1/37, 48/512 High and 96/256, with automation and
CC 11; the model restored before and after prepare; Guts values changed): all three labs are bit
for bit main's after each part. A throwing engine showed the fallback to the model's own parts.
What changed on purpose:
- WahLab saves what the pedal input worked out before a rebuild, as the other labs did.
- A part value reaches WahLab's tuned model (a taper that follows the parts, the peak table) with
  the rebuild, once the values settle, not 250 ms before the circuit has them.
- A rebuild with the model's own part values starts from new engines.

### 3. One name and one key for the Guts

**What.** One concept has three names today:
- **Guts:** `GutsPanel`, `gutsValues`, and the UI.
- **Dev:** `DevTuning`, `DevPanel` and `DevTweaks`; the `"dev"` state child and preset node;
  editorshot's `dev-<id>.png`; `devCheck`.
- **Parts:** `PartTweaks`, `PartsPanel`.

Use Guts for the concept, with a `"guts"` key, and Parts for the part values. The `"dev"`
Identifier is defined four times: `LabProcessor.cpp:7`, `PartTweaks.cpp:4`, `DevTuning.cpp:6` and
`Presets.cpp:12`. Define it once, in one header. The plugintests can keep a string literal, since
they check the saved format.

**Why now.** The key is in every saved project and preset. Until the first release it can change
without readers for the old one; after that it is frozen.

**Risk and check.** Low; this is a mechanical rename. **Size.** S. Do it with 2, which touches the
same files.

**Done.** The key is `LabProcessor::kGuts` (`"guts"`), in the state and in preset files, with no
reader for `"dev"`. WahLab's `DevTuning` is `WahGuts` and its `DevPanel` is `WahGutsPanel`
(`GutsPanel` is core's base); the processor's `dev()` is `guts()`. editorshot writes
`guts-<id>.png`, and the plugintests' `devCheck` is `gutsCheck`. Checked as refactor 2 was: the
render hashes (their Guts cases now through the `"guts"` node), the plugintests and the shots are
main's.

### 4. Lab editor scaffolding into PedalEditor

**What.**
- **The display frame.** `PedalEditor` paints it (glass, title, meters, reflection), taking a few
  parameters. FuzzLab and PhaseLab paint only their middle row (`paintSlider` / `paintSweep`).
  - Their frames differ in their numbers: name height 44/38, and meter segments 24/28 against
    12/25.
  - FuzzLab without Tone also moves the top row.
  - WahLab's display has fixed-size rows and side-by-side meters, so it does not fit this frame
    without changing its look. Leave WahLab's frame as it is, but have its `Overlays.cpp` use the
    base title row and getters instead of its own `paintTopRow` and `DisplayState` copies.
- **`addDisplaySlider(paramId, tip)`.** It takes the double-click default from the parameter, which
  replaces WahLab's hard-coded `0.5` (`PluginEditor.cpp:104`). Use it for FuzzLab's Tone and
  WahLab's Contour.
- **`addTreadle(layer, paramId, tip, frame)`.** WahLab (`:78-86`) and PhaseLab (`:49-60`) repeat
  this setup. The frame source differs on purpose: WahLab follows `getEffectivePedal()`, so that
  the auto-wah moves the art.
- **A default model list.** Build it in the base from `labModels()`, `modelId()` and
  `selectModel()`. This replaces the three overrides, `wahNames()` and `wah::models::indexOf`.
  `modelIndex()` runs every frame, so cache the ids in the constructor.
- **A base `controlMoved`** that shows units and short source names. It needs fix 5 first.
- **Small shared pieces.**
  - One `KnobArt` struct, with `drag` (WahLab's addition).
  - `GutsPanel::addPartRow(const PartSpec&)`, for both `DevPanel.cpp:36-41` and
    `PartsPanel.cpp:16-21`. Done with refactor 2.
  - Make `createGuts()` public, so that `EditorShot.h` calls it. Then drop the two `createGutsPanel`
    statics, and WahLab's editorshot no longer builds `WahGutsPanel` itself.

**Risk and check.** Low-medium; the changes are visual. Use editorshot diffs for all three labs.
Then test:
- double-click reset
- automation
- the pedal hit areas
- switching to a model without the extra knob
- the auto-wah moving the treadle art

**Size.** M.

**Done**, in four commits. The base controlMoved came with fix 5.
- The editor takes the model list from `CircuitLab` (`modelIndex`, `modelNames`, `setModel`), not
  from `labModels()` and `modelId()`: `modelId()` reads the saved state, which runs ahead of the
  model in use while a restored project is applied.
- `ui::KnobArt` and `addKnobs`, `addTreadle`, `addDisplaySlider`; `createGuts` public, editorshot's
  `shootGuts`.
- `paintDisplayFrame` and `displayRows` draw FuzzLab's and PhaseLab's display. The editor follows
  the footswitch (`CircuitLab::isOn`), so the labs no longer poll it. WahLab keeps its rows (now
  `WahDisplayRows`, its sweep `paintPeakRow`), but its title row is `paintTitle`, and it reads the
  editor's getters.

Render hashes, plugintests and every editorshot, the tooltips' included, are main's. What changed
on purpose: on WahLab's display, a control being turned shows at the other labs' sizes (24/32, was
22/30); the display sliders repaint the display on every move and at a drag's start and end
(FuzzLab polled its Tone, WahLab did not repaint at a drag's ends); FuzzLab's hover guard on its
title, redundant, is gone. Not tested, as they need a host or a mouse: the list above.

### 5. Model and engine boilerplate into core/dsp

**What.** Every move below is bit-identical:
- **`defaultParts()`/`numParts()`:** the same logic in `FuzzModel.h:77-86`, `PhaseModel.h:177-186`
  and `WahModel.h:90-99`. Make a template over `std::array<PartSpec, N>` in `Parts.h`; `kMaxParts`
  is 6, 6 and 4.
- **`KnobSpec`, `knobToPot` and `BiasPoint`:** identical in FuzzLab and PhaseLab.
- **`Probe`:** in `FuzzModel.h:44` and `PhaseModel.h:64`. PhaseLab's adds a `stage` field.
- **Engine configs:** `{source, diCompensation, parts}` three times. Make it
  `EngineConfig<PartValues>`.
- **DI compensation:** about three lines per engine. Make it an input stage in `Source.h`.
- **`models::find()`:** identical in all three `Models.cpp`.
- **The start-position block:** in `Fuzz.cpp:12-18` and `Phaser.cpp:122-128`. Fuzz's also takes the
  guitar volume.
- **The thermal voltage:** `0.0258646` appears seven times (`DKCircuit.h:49, 67, 84, 93, 106`,
  `Transistors.h:93`, `SmallStone.cpp:76`). Make it one constant.
- **FuzzLab's part indices:** its five model files use raw `parts[0..5]`. Use named enums, as
  PhaseLab and WahLab do.
- **WahLab model helpers:**
  - `BadHorsie2.cpp:104-105` can use `pedal::addTrimmer`; the values and order are the same.
  - `WahModel::pedalToPot` can call `taper()`. That is identical for `taperBase ≥ 1`, which every
    model and `WahGuts.cpp:73` ensure.

**Why.** `ModelLab` relies on these by convention (`ModelLab.h:15-18`). Types make the convention
explicit, and CompLab copies less.

**Risk and check.** Low; every model's bench output must hash the same, with unchanged iteration
counts. **Size.** M.

**Done**, in four commits.
- `core/dsp/Model.h` (new) has `KnobSpec`, `startRotations`, `Probe`, `BiasPoint` and `findModel`.
  `knobToPot(i, r)` is now `knobs[i].toPot(r)`. FuzzLab's probes gain PhaseLab's `stage`, which
  stays 0 there. Each lab's `models::find()` is a one-line call in its `Models.h`.
- `Parts.h` has `defaultParts` and `numParts` over the spec array. The models keep both as
  one-line members, because `ModelLab`, `CircuitLab` and the tools call them.
- `Source.h` has `EngineConfig<PartValues>` (the three configs are aliases) and `InputStage`
  (the DI compensation).
- `kThermalVoltage` is in `DKCircuit.h`. FuzzLab's models have part enums (the Fuzz Face has one
  per model). The Bad Horsie 2 uses `addTrimmer`, and `pedalToPot` uses `taper()`.

The check was a temporary patch to `Bench.h` and the tools, never committed, that hashes every
run's output. It ran 204 runs: each model at both rates, with six inputs (single coil, line,
humbucker, the two pickups without DI compensation, and the parts +10 %). All matched a build of
main bit for bit, with the same iterations and fallbacks. The patch caught a DI stage switched off
on purpose. Render hashes, plugintests, editorshots and pedaltest matched main, and
`bench.py --check` passes.

### 6. Presets.cpp split by job

**What.** `core/plugin/Presets.cpp` (474 lines) does three jobs. Give each its own home. (A
fourth, the settings folder, moved to `MakerFolder.h` with 1b.)
- **The sound format:** `capture`, `apply`, `same`, `gutsOf`, `readXml`, `write` and `sixDigits`.
- **The library:** rescan, `freeName`, save, rename, remove, import, export, `load` and `canSave`.
- **The A/B slots:** a class of their own.

Smaller changes inside the split:
- **One `fileFor(name, keep)`** for the three legal-name and `getNonexistentSibling` sites
  (L343-344, 382-383, 422-423). They differ on purpose:
  - save-as reuses your own preset of that name
  - rename keeps its own file
  - import takes `freeName` first

  So the helper needs that parameter.
- **One "is this a user preset" test**, for L359-361, 372-375 and 399-401, `canSave` (L354-355) and
  `TopBar.cpp:360`.
- **No more `friend class Presets` (`LabProcessor.h:95`).** Presets uses it to call
  `stateRestored()` (`Presets.cpp:187`) and `stateChanged()` (`:475`). Give `LabProcessor` a public
  way to apply a sound instead.
- **Stop rebuilding the sound 10 times a second.** `TopBar::update()` calls
  `presets.slot(active())` that often while an editor is open, and each call builds a ValueTree,
  parameter arrays and NamedValueSets. Cache an edited flag, or compare without building a tree.

**Risk and check.** Low-medium. The preset and state formats must stay byte-identical
(`docs/development.md:179-197`). First add sandboxed round trips that cover:
- playing controls and factory defaults
- Guts values
- duplicate names on import
- both slots after rename, delete and project reload

Compare an exported preset byte for byte, and use editorshot's `shootPresets`.

**Size.** M.

**Done**, in two commits.
- `core/tools/presettest.cpp` (new, in CI) drives the presets and slots on a stand-in
  `LabProcessor`. It covers each round trip above, plus saving, export and files that are not
  presets. On Linux it also checks deleting: it points `HOME` and `XDG_DATA_HOME` into its
  sandbox, so gio's bin is the run's own. Elsewhere it leaves that check out, so a run never
  fills your bin. Given a folder, it keeps the files and states it wrote.
- `Sounds.*` holds the sound format. `playsLike()` compares what plays with a preset without
  capturing it, each value as a captured sound would hold it, so `edited` comes out the same.
- `AbSlots.*` holds the slots (`Presets::slots()`). The library tells them through `play`,
  `renamed` and `removed`.
- `Presets` keeps the library, with `fileFor()` and `yours()`.
- `LabProcessor` gains public `modelName()`, `playModel()` and `stateChanged()`, and the friend
  is gone. `SaveBox` and `BlindVeil` now take the lab.

presettest's output and its 47 files (presets, exports, states) are byte for byte those of the
code before the split. Render hashes, plugintests, pedaltest and editorshot's preset shots match
main. presettest caught a rename that left slot B behind, and a `playsLike` that always matched.

### 7. TopBar.cpp split, shared dialog pieces, Look owns the colours

**What.**
- **Split the file.** `core/plugin/TopBar.cpp` (720 lines) holds five classes: PresetList 22-107,
  ConfirmCopy 110-149, TopBar 151-582, SaveBox 586-687 and Toast 691-718. The menu code is
  335-469. Move them out:
  - PresetList and the menu actions go to `PresetMenu.cpp`.
  - ConfirmCopy and SaveBox go to `Dialogs.cpp`, on a small callout-dialog base: a title, a note,
    Cancel, an amber OK, and dismiss.
  - Toast goes to `Toast.h`.

  The bar itself is then about 300 lines.
- **Replace the four `frame = 2` lines** (L247, 273, 409, 415) with a `refreshNow()`.
- **One helper each** for:
  - dismissing a callout: 5 sites (`TopBar.cpp:144, 614, 619, 651`, `Settings.cpp:142`)
  - the EDITED pill (`TopBar.cpp:558-568`, `GutsPanel.cpp:228-236`)
  - the styled Viewport (`TopBar.cpp:34-37`, `PedalEditor.cpp:46-49`)
  - the wheel-step accumulator (`TopBar.cpp:239-246`, `Controls.cpp:63-67`)
- **Text width.** Move GutsPanel's `textWidth()` (`GutsPanel.cpp:17`) into `Theme.h` for the 8
  other `getStringWidth` sites.
- **Look:** drop per-control colours that only repeat what `ui::Look` gives:
  - SaveBox's TextEditor colours: `TopBar.cpp:609-610` repeat `Look.cpp:24` and `:26`
  - the kText title labels
  - Settings' ComboBox colours
  - `GutsPanel.cpp:151`
- **Look:** move the real overrides into Look:
  - the kDim note labels (via a Theme helper)
  - the amber focused outline
  - the ComboBox arrow
  - the ScrollBar thumb (`TopBar.cpp:37`, `PedalEditor.cpp:49`)
- **Look:** give the model menu the editor's look (fix 6).
- **Optional:** move `GutsWindow` and `FitIn` (`PedalEditor.cpp:17-73`) beside the dialogs.

**Keep as they are; they differ on purpose:**
- `kRaised == kPanel`: a separate role.
- SupportAsk's quieter checkbox.
- BlindVeil's card-scaled button.
- The two 400 ms click guards: they stamp at different moments.

**Risk and check.** Low; this is message-thread UI only. Keep the `SafePointer` guards and the
menu's look lifetime. Use editorshot's presets, menu, savebox, A/B, blind and settings shots. Also
close the editor while a file chooser is open, and enter blind mode during a pending copy.

**Size.** M–L (2–3 days).

**Done**, in three commits. First editorshot gained `copy.png` (the copy question in its callout)
and `rename.png`, for a before and after of the dialogs.
- `TopBar.cpp` is the bar (298 lines). `PresetMenu.cpp` has the list and the menu's actions,
  still the bar's methods, so the `SafePointer` guards, the chooser and the menu's look are as
  they were. `Dialogs.*` has `Dialog` (title, Cancel, amber OK, `close()`), `ConfirmCopy`,
  `SaveBox` and `dismissCallout()`. `Toast.h` has the toast.
- The note is not in the base: the copy question's is 13 px, the save box's two are 12 px and
  placed apart. Theme.h's `dimLabel()` styles each.
- `refreshNow()`, Theme.h's `textWidth()`, `paintEdited()` and `scrollUpDown()`,
  `WheelSteps` (Controls.h) and `AbSlots::letter()`. The bar's constructor now calls
  `refreshNow()`: its `update()` never compared (frame 1).
- Look sets the amber focused outline, the amber ComboBox arrow and the dim scroll bar thumb.
  The repeated colours are gone, and ExpressionSettings takes `font()` and `dimLabel()` too.
- The model menu had the look already (fix 6). `GutsWindow` and `FitIn` stay in
  `PedalEditor.cpp`, their one user.
- A fix found on the way: the save box's name started white, in JUCE's default font. It was set
  before the box had a look, and a TextEditor styles text as it is added. Font and colour now
  come first; savebox.png and rename.png change in the name only.

editorshot's 128 shots match the code before the split (but the known false alarms). A scratch
harness, run on both, gave the same 30 lines: Cancel, Escape and Return close the boxes, Copy
copies and says so, blind mode turned on while the question is open stops the copy, and the
bar's and a toggle's wheel step, smooth scrolling adding up and starting over when it turns. It
caught Cancel left open and the wheel's sum kept when it turned. Render hashes, plugintests,
presettest and pedaltest match main. Not run: closing the editor while a file chooser is open
(that code moved unchanged).

### 8. Engine tools: one transient runner and argument parser

**What.**
- **A checked CSV writer and sine-transient runner** in `core/tools`, for `fuzztool.cpp:56`,
  `phasetool.cpp:176` and `wahtool.cpp:99`. wahtool tracks only the maximum iteration count; the
  other two track mean and maximum.
- **Argument parsing** in `Args.h`: positions and `nocomp`.
- **One models × rates benchmark driver** on top of `Bench.h`, for `wahtool:233-247`,
  `fuzztool:99-113` and `phasetool:273-287`.
- **wahtool's `response`** split into two commands.

This fixes fix 4.

**Your call:** fuzztool has no `loudness` command. FuzzLab's level trims come from 220 Hz sines
(e.g. `BigMuff.cpp:89`). WahLab and PhaseLab use the BS.1770 riff (`docs/development.md:233, 610`).
Matching them would change FuzzLab's levels.

**Risk and check.** Low. Keep the column names, numeric precision, arguments and the Newton
summaries that the Python scripts parse. Compare CSVs byte for byte. An unwritable destination must
give a clear error and a nonzero exit.

**Size.** S.

**Done**, in two commits.
- A fix first: the tools checked only that a file opened, so a write that failed after it (a full
  disk, `/dev/full`) went unnoticed and the tool exited 0. `args::close()` checks the writes and
  ends the tool with "cannot write <path>" (exit 1); `wav::write` reports a failed write, and
  `render` says why it exits 1.
- `tools::sineTransient` (`core/tools/Transient.h`) is the three `tran` commands. wahtool now
  prints the mean iterations as well; compare.py reads only fuzztool's and phasetool's line,
  which is unchanged.
- `bench::runModels` (`Bench.h`) is the three bench loops, and `args::model` (`Args.h`) the
  three `--model` parsers. Fix 4 had already done `nocomp`; the positions stay `std::atof`,
  each command's own.
- wahtool's peak table is `curves` now; `response` is the frequency response only.

84 runs of every command of the three tools, errors included, wrote the same 34 CSV and WAV
files byte for byte, the same output and exit codes, and the same bench counts. The only
differences were wahtool's tran line and the failed writes, which now end in an error.
`bench.py --check` shows no rise.

### 9. SPICE scripts: one ngspice runner and measurement module

**What.** One shared Python module holding:
- the ngspice lookup, done lazily rather than at import: `get-ngspice.sh` runs at import in
  `fuzzlab compare.py:34`, `phaselab compare.py:42` and `wahlab run_sweep.py:31`
- the retry-at-looser-tolerances runner
- `harmonics()`, the RMS error and `out_dir()`

Circuit decks, cases and tolerances stay with each lab.

**The runner must reject a run whose output says "source stepping failed",** as only PhaseLab's
does today (`phaselab compare.py:55-67`; its docstring says why). FuzzLab's and WahLab's loops
check only the exit code, so they could accept a run that stopped at the wrong operating point.

**Also:**
- **`harmonics()`:** WahLab's rounds the period and keeps DC. It gives the same numbers as the
  others for WahLab's tones, so one version can serve all three.
- **Shared cases:** FuzzLab's `CASES` for `fuzzface_si` and `fuzzface_ge` share 12 lines.
- **WahLab's three AC runners** (`run_sweep.py`, `fit_gcb95.py`, `measured.py`) differ on purpose:
  one sets RLdc, one uses an edited lib. Share only their core.
- **Stale paths:** fix the `uv run reference/...` paths in the wahlab reference scripts.

**Risk and check.** Low; the plugins are not affected. The reports in `reference/out` are tracked,
so regenerate them and diff. Review any change to how something is measured separately from the
move.

**Size.** M.

**Done**, in two commits.
- First the reports, regenerated by the unchanged scripts: they predated engine changes made
  since. The Tremulator's LFO rate at SPEED 0.75 moved from 4.029 to 4.026 Hz (SPICE 4.028),
  and six wah response plots changed, with no change to their numbers. The tools of a build
  from before the refactors give the same output, so the refactors did not cause it.
- `core/spice/ngspice.py` holds the lookup (on first use), `run()` (each tolerance in turn;
  a run that needed source stepping, or wrote no data, does not count), `out_dir()`,
  `rms_error()` and `harmonics()`. WahLab's three AC runs share `ac_db()` in `run_sweep.py`.
  The Fuzz Faces share one case list, and the usage lines give the path from the repo.

All 85 reports and every script's output came out byte-identical, WahLab's on the shared
`harmonics()` and RMS error too: its tones divide 96 kHz, and its output has no DC to speak
of. So nothing measured changed, and no deck needed source stepping. A stand-in ngspice
checked the runner: a source-stepping run rejected, then every try failing, then a try that
writes no data after a rejected one (PhaseLab's old loop read the stale file). An unknown
model id now exits without fetching ngspice.

### 10. pedal.py split, then re-render

**What.** Split `core/assets/pedal/pedal.py` (1733 lines, the largest file in the repo) into modules
under `core/assets/pedal/`, one per job: layout, materials, geometry, controls and rendering. Break
up `art()` (L1462-1658). While there:
- **mat_rubber:** use `Nodes`, instead of its own copies of `Nodes.mix`/`remap`
  (L354-370 against L137-164).
- **Materials:** share them between controls. Today each knob, toggle, cable and footswitch makes
  new ones on every call.
- **Files:** use `with` for the three `open()` calls (L1407, 1409, 1475).
- **Dead code to remove:**
  - `surface=z` (L1117)
  - `prints = smudge` (L280)
  - the `quad if … else quad` ternary (L626)
  - the flute_cut/Sphere filters (L1364)
  - the overwritten workbench settings (L1708, L1718)
  - `controls` (L1672)
- **WahLab-only values:** move `L` (used only in `stage()`) and `MARGIN` into WahLab's script.
  `MODEL_STEPS` is shared by WahLab and FuzzLab, so it stays.
- **FuzzLab's `build_pedal.py`:** drop the unused `import bpy`, and replace L41-51 with
  `brushed_grain(...)`.
- **`rocker.py`:** drop the unused `t`, and `SLOPE = 0.0`, which does nothing.

**Then re-render.** Every lab's manifest hashes `pedal.py`, and also that lab's `build_pedal.py` and
`rocker.py` (`art_inputs`, `pedal.py:1383-1395`). So this makes the art of all three labs stale.
Re-render the release art of all three. Also re-render the WahLab preview, which lets the 795 px
fallback go (see cleanups).

**Risk and check.** Low-medium, and visual only: no plugin code changes. Before the split, render
previews of all three labs. After it, render them again on the same machine and compare them pixel
by pixel. A pure move, and sharing identical materials, should change no pixel. If a shot differs,
find out why before the release renders.

**Size.** M of work, plus the render time (hours per lab, unattended).

**Done**, in two commits; the re-render is still to do (10b).
- `core/assets/pedal` is a package: `layout`, `geometry`, `materials`, `controls`, `model` (the
  casting, jacks, plugs, cables), `stage` (studio, camera, greybox), `art` and `expression`;
  `__init__.py` lists them and holds `main()`. The labs import from the modules. `art()` is in
  steps: the scene, one function per kind of layer, the preview and release renders, the
  display. `art_inputs()` hashes the package's modules a lab loaded.
- The dead code is gone, the files are read with `with`, FuzzLab uses `brushed_grain()`, and
  rocker.py lost `t` and `SLOPE`. `L` was not WahLab's alone: it placed every lab's stage, so it
  is `STAGE_Y` in stage.py. `MARGIN` is in rocker.py.
- Second commit: `materials.shared()` makes each material once a scene (WahLab: 128 materials,
  now 68), and the rubber uses `Nodes`.

Checked without rendering: a scene dump at every render call of each lab's release art
(renders stubbed): settings, camera, world, every object's transform, flags, geometry and
material graph (by structure, not node names). It is the same as before for all three labs.
The one change is the rubber's roughness maximum, which now clamps as `Nodes.math` does; its
inputs are within 0..1 already, so that changes nothing. The preview renders are the same
pixels. The `-- scene` smoke test passes. The build warns that the art is out of date, and
works.

One thing found: FuzzLab's switch-plate grip and rim (a bevel with hardened normals) get
different normals on every run of Blender, by up to 0.13. So their pixels differ slightly
between two renders of the same code (up to 7/255 in the preview).

### 11. DKCircuit: dense solvers out now, a port table with the next device

**What.**
- **Now, at low risk.** Move `luDecompose`, `luSolve`, `smallSolve`, `solveOne`, `dotAdd` and
  `addProducts` (`core/dsp/DKCircuit.cpp:15-136`) beside `Mat` in `Dense.h`, inline in the header.
  Keep `solveOne` separate from `smallSolve`: it is a deliberate hot-path version (f2d5336).
- **With CompLab's first new device type.**
  - Build a per-port table in `prepare()`, holding each port's nodes, current indices, block,
    limit and whether it can be shunted.
  - The table replaces the `firstXPort` if-chains in `portA`, `portB`, `blockStart`, `blockSize`
    and `limitOf`, and the raw index check at `cpp:293`.
  - Each device's currents and limit go in `Devices.h`.
- **Optional.** Pass the DC and shunt context explicitly, instead of the member flags (`charging`,
  `shunt`, `shuntToFlip`, `flipFrom`) that `currents()` reads implicitly.

**Why.** Today one new device kind touches about ten places:
- the struct and vector, and the add function
- `nv` in `prepare()` (`cpp:416`) and the `firstXPort` chain
- `portA`, `portB`, `blockStart`/`blockSize` and `limitOf`
- a loop in `currents()`, the shunt check, and the comment at `h:224`

**Risk and check.** High; this is the hot loop. Moving code can change what the compiler inlines
and which multiply-adds it fuses. Required:
- bench hashes bit for bit the same
- iterations and fallbacks identical (`python3 tools/bench.py --check`)
- instruction counts no worse
- all three labs' SPICE reports compared before and after

Watch the Small Stone's LFO flips and the wah's moving inductance.

**Size.** M–L.

**Done**, the dense solvers; the port table is 11b.
- The six functions are in `Dense.h`, inline, their code as it was; DKCircuit.cpp names them in
  one using-declaration.
- `Dense.h` reaches every plugin's sources through DKCircuit.h, and those build with JUCE's
  warnings, `-Wfloat-equal` among them: the four exact zero tests (pivots, a multiplier) gave 156
  warnings. They call `isZero()`, a plain `x == 0.0` with that warning off around it. Written as
  `std::abs(x) <= 0.0`, which is the same for every x, it cost up to 0.8 % more instructions in the
  heavy models.

Checked:
- a hash of every output sample of every model, in six variants (three sources, DI compensation
  off, every Guts part at +10 %) at both rates, 204 runs: the same, with the same iterations and
  fallbacks; `bench.py --check` passes
- instructions per sample, mean and busiest block: 0.3 to 1.6 % fewer in every model
- every lab's reference reports regenerated byte for byte
- the plugins' render hashes and plugintests as before; no build warnings
- on x86-64, whose default target has no fused multiply-add. On arm64 (the macOS build) Clang
  fuses only within one expression, before inlining, so where a function is defined cannot change
  it.

## Cleanups

These are all bit-identical unless noted. Together they are about S–M.

**DSP**
- **Remove `Branch::variable`** (`DKCircuit.h:187`). Keep `addResistor`'s argument: it feeds
  `variableIds`.
- **Remove members with no callers:**
  - `DKCircuit::inductorNodes`, `numOutputs` and `addPjf`.
  - `Phaser::numControls`, `lfoOutput`, `positions`, `mode`, `control` and `model`.
  - `Fuzz::positions` and `model`.
  - `AudioPath::stage`.
  - `Photocell::ohms` and `VactrolCell::ohms`.
- **Narrow these:** make `Wah::setVoicing` private, and let `AudioPath::addOta` return nothing.
- **`WahModel::rangeMin`.** It is −12 on all six models, which is the Range parameter's own minimum,
  so it never clamps. Remove it together with its description at `docs/development.md:213`, or keep
  it as a hook: your call.
- **Use `phase::kSpeed`** where PhaseLab's processor hard-codes the speed pedal's role as `0`
  (`PluginProcessor.cpp:7`).
- **Measure the bias only when the parts change.** ModelLab measures it at every rebuild
  (`gutsChanged`, `ModelLab.h:110`), so also on Source and Quality changes, though the measurement
  uses neither. Each is a full `Engine::prepare` on the message thread. (Measuring twice when the
  part values settle went with refactor 2.)

**Done**, the DSP ones but `rangeMin` (your call). ModelLab keeps the model and part values it
measured the bias for, and measures again only when one differs. DKCircuit.h lost `<utility>`
with `inductorNodes`. Checked: every model's output hashed (204 runs) the same, with the same
iterations and fallbacks; the plugins' render hashes, plugintests and shots, the Guts panels'
bias included, as before.

**Plugin UI**
- **Tooltips to the front.** Replace the `dynamic_cast` loop at `PedalEditor.cpp:505-506` with
  `tooltips.toFront(false)`.
- **Art.**
  - Remove `Layer::fixedCapRadius`, `capReference` and the cap branch.
  - Remove the 3840 × 2576 `size` fallback.
  - Remove the 795 px `height_mm` fallback after the WahLab preview art is re-rendered (see 10):
    its gitignored manifest still lacks `height_mm`.
  - Keep the `layout_width` fallback: WahLab's and FuzzLab's release manifests rely on it.
- **UpdateCheck.**
  - Drop the unused difference between `failed` and `upToDate`.
  - Fix the comments at `UpdateCheck.h:4` and `Settings.h:60`.
  - Use one kind of lock (it mixes a `CriticalSection` and a `std::mutex`).
- **Unused signatures.**
  - `loadManifest`'s `file` parameter is always defaulted.
  - `addKnob`, `addToggle` and `addSwitch` return values that every caller ignores.

**Done**, all of the plugin UI ones (`addKnob` returned nothing already). The previews were
re-rendered with `height_mm`, so the 795 px fallback went too. UpdateCheck's up to date and failed
are one state, `nothingNew`. With the code touched, two of the small runtime points below: the
wrap-safe timers and the model menu's SafePointer. Checked: the plugins' render hashes,
plugintests and shots as before.

**Build and tools**
- **WahLab's build.**
  - Remove `WAHLAB_LTO`.
  - Give WahLab's test targets the lab prefix (`plugintest`, `editorshot`), and update
    `build.yml:57, 78`.
- **Per-lab CMake.** Add `pedallab_add_engine()` beside `pedallab_add_lab()` for the roughly 35
  lines of engine boilerplate each lab repeats.
- **bench.py and its report page.**
  - `bench.py --report` and `--check` should not build first.
  - `taskset -c 2` fails on machines with fewer than 3 CPUs.
  - `bench-report.html` has a duplicate `.mini` rule (L62-63), and repeats the lab, colour and rate
    tables that `bench.py` holds.
- **`collect-licenses.sh:2`** says "every WahLab binary", but it is used for every lab.

**Done**, all of them. `--check` still builds: it measures, and CI's main build does not make
the engine tools. WahLab's test tools are `wahplugintest` and `waheditorshot`; a build folder
keeps the old `plugintest` and `editorshot` binaries until they are removed. Checked: the plugins'
render hashes, plugintests and shots as before; `bench.py --report` from a folder with no build;
the report page's screenshot the same pixels as before.

**Small runtime points.** Each has a low payoff, so do them when touching the code:
- **The Learn race.** `PedalInput::startLearn` sets `learnReset` and then `learning`. If Learn
  starts between `beginBlock` and the MIDI loop, one block can count stale changes from an earlier
  Learn. One state handshake closes it.
- **The sweep meter.** PhaseLab feeds it every oversampled sample, with a `std::log` for the
  Uni-Vibe and the Small Stone. Feed it once per host sample instead.
- **SafePointer.** Use one in `showModelMenu`'s callback, as every other async callback does.
- **Wrap-safe timers.** Use wrap-safe millisecond comparisons at `PedalEditor.cpp:409` and
  `GutsPanel.cpp:206`.
- **Text layouts.** Tooltips parse and lay out each tooltip twice. About, SupportAsk and Tooltips
  rebuild their TextLayouts in every `paint()`.

## Later, or your call

- **DKCircuit's port table.** Do it with CompLab's first new device (see 11).
- **Changes to the sound.** These are your call, each checked with bench hashes:
  - **Dummy `lug` nodes** in the Phase 45, Phase 90, Small Stone and Tremulator LFOs. Each adds an
    MNA unknown and a Woodbury column, which cost in `prepare()` and while the knob moves.
  - **One Cry Baby core for GCB95 and V847.** They share a 24-element topology and differ in two
    values. Their node order differs, so the rounding changes.
  - **`OpAmp.h:31`'s π.** It is 7 ULP short; fixing it changes the Tremulator's output.
  - **FuzzLab's loudness calibration** (see 8).
