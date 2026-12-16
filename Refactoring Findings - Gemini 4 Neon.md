# PedalLab Refactoring Findings — Gemini 4 Neon

Read-only audit of the entire PedalLab codebase (`core/`, `plugins/{wahlab,fuzzlab,phaselab}/`, `tools/`, `CMakeLists.txt`, and `.github/workflows/`; ~21.6k lines across C++, CMake, Python, and HTML).

**Why the drift exists:** WahLab was built first; FuzzLab drove extraction of the shared abstractions in `core/plugin/` (`LabProcessor`, `LabParameters`, `ModelLab`, `PartTweaks`, `PartsPanel`, `StereoCircuit`, `Bypass`, `PedalEditor::paintTitle`); PhaseLab built on `ModelLab` and pulled `PedalSetup`/`ExpressionSettings` out of WahLab into `core/plugin/`. That history left WahLab bypassing most of the core layer it inspired, three parallel test/tool/SPICE stacks drifting apart, several god-files (`DKCircuit.cpp`, `TopBar.cpp`, `Presets.cpp`, `PedalEditor.cpp`, `pedal.py`), and inconsistent UI/threading idioms left by separate implementation passes.

---

## Summary Table (Ranked by Value)

| # | Refactor | Category | Risk | Size |
|---|---|---|---|---|
| 1 | Unify `WahLab` onto `core/plugin` processor, Guts, and editor stack | Duplication + Drift + Bugs | Medium | L (3–5d) |
| 2 | Decompose `core/dsp/DKCircuit.cpp` (988 L) & replace index-range port dispatch | Oversized file | High | L (3–4d) |
| 3 | Decompose `core/plugin/TopBar.cpp` (719 L) & unify modal/UI primitives | Oversized file + Drift | Low–Med | M (2–3d) |
| 4 | Split `core/plugin/Presets.cpp` (495 L) & fix 10 Hz `ValueTree` churn | Oversized file + Perf | Medium | M (2d) |
| 5 | Fix audio-thread safety, threading consistency & hot-path waste | Drift + Bugs | Medium | S–M (1–2d) |
| 6 | Decompose `core/plugin/PedalEditor.cpp` (463 L) & share lab editor boilerplate | Oversized file + Duplication | Low–Med | M (2–3d) |
| 7 | Deduplicate `plugins/*/tools/` (`plugintest`, `*tool`, `editorshot`) & `CMakeLists.txt` | Duplication + Drift | Low | M (2–3d) |
| 8 | Extract shared DSP model/engine primitives into `core/dsp/` & clean model quirks | Duplication + Perf | Medium | M (2d) |
| 9 | Consolidate SPICE Python runners & modularize `core/assets/pedal/pedal.py` (1,733 L) | Oversized file + Duplication | Low–Med | M–L (2–4d) |
| 10 | Prune verified dead code, over-exposed APIs, unused scaffolding & stale docs | Dead code | Low | S (0.5–1d) |

---

## 1. Unify `WahLab` onto the Shared `core/plugin` Processor, Guts, and Editor Stack

**What**
- Extract the non-knob-specific lifecycle from `core/plugin/ModelLab.h` (or add a thin `EngineProcessor<Model, Engine>` base beneath `ModelLab`) so `plugins/wahlab/plugin/PluginProcessor.h/.cpp` (362 L combined vs 92 L FuzzLab / 77 L PhaseLab) stops reimplementing `prepareToPlay`, `parameterChanged`, `stateRestored`, `handleAsyncUpdate`, `modelFromState`/`setModel`/`labModels`/`selectModel`, `configure` oversampling/locking, `processBlock` boilerplate, and `toSample` NaN/clamp.
- Refactor `plugins/wahlab/plugin/DevTuning.h/.cpp` (294 L) to compose `core/plugin/PartTweaks` for `"dev"` `ValueTree` read/write, clamping, node pruning, `onStateChanged`, `kSettleMillis` debounce, and `ui::partText()` formatting (keeping only WahLab's travel tweaks, live `WahModel` handoff, and background peak measurement — and lazily creating its `ThreadPool` only when measuring). Deduplicate `DevPanel.cpp:36-41` against `PartsPanel.cpp:16-21`.
- Replace `plugins/wahlab/plugin/Overlays.cpp:12-27` (`paintTopRow`) with `PedalEditor::paintTitle`, resolve the shadowed `ui::paintSweep` name (`Overlays.cpp:31` shadows `core/plugin/Screen.h:37`), and align `WahLabEditor::controlMoved` with `FuzzLabEditor`/`PhaseLabEditor` (plus normalize `Parameters.cpp:39-70` where `range`/`attack`/`release`/`rate` set both `.withLabel()` and unit strings inside `StringFromValueFunction`).

**Why**
- Eliminates **~350–400 lines** of duplicated plugin code across `PluginProcessor.*`, `DevTuning.*`, `DevPanel.*`, and `Overlays.*`.
- Fixes **four live behavioral regressions caused by drift**:
  1. **Missing units & verbose source text on WahLab's display:** `WahLabEditor` relies on `PedalEditor::controlMoved()` (`PedalEditor.cpp:217-219`), which prints `param.getCurrentValueAsText()` without `withUnit()` or `params::sourceName()`. Turning `DRIVE`, `LEVEL`, or `BOOST` omits `"dB"`, and toggling `SOURCE` displays `"Vintage + single coil"` instead of `"SINGLE COIL"`.
  2. **Stale model on pre-`prepareToPlay` state restore:** `WahLabProcessor::handleAsyncUpdate()` (`PluginProcessor.cpp:52-55`) consumes `needsConfigure.exchange(false)` without calling `setActiveModel(modelFromState())` when `hostRate == 0.0`, unlike `ModelLab.h:226-229`.
  3. **Missing DC-failure fallback & untuned pot init:** `WahLabProcessor::configure()` (`PluginProcessor.cpp:118-121`) has no `try/catch` fallback to `m.defaultParts()` when Guts part values fail DC convergence (`ModelLab.h:284-289`), and initializes `e.setControls(wah::pedalToPot(m, ...))` with untuned `m` instead of `devTuning.tuned()`.
  4. **Idle background thread per instance:** `DevTuning.h:95` instantiates `juce::ThreadPool pool{1}` on every WahLab instance even if the user never opens Guts.

**Risk:** **Medium** — touches WahLab's audio-thread `processBlock`, state restore, and live travel/measurement handoff. Well covered by `plugins/wahlab/tools/plugintest.cpp` (542 L of VST3/LV2 checks) and `editorshot`.

**Size:** **L** (3–5 days; splits cleanly into 3 PRs: display/editor, `DevTuning`→`PartTweaks`, processor base).

---

## 2. Decompose `core/dsp/DKCircuit.cpp` (988 L) & Replace Index-Range Port Dispatch

**What**
- Split `core/dsp/DKCircuit.cpp` (988 L) + `core/dsp/DKCircuit.h` (328 L) into focused components while keeping hot-loop math inlineable:
  1. **Dense linear algebra (`core/dsp/Dense.h` + `LinearAlgebra.h`):** Move `luDecompose`, `luSolve`, `smallSolve`, `solveOne`, `dotAdd`, and `addProducts` (`DKCircuit.cpp:14-136`) alongside `detail::Mat`, and unify `smallSolve`/`solveOne` (currently two near-identical Gaussian elimination routines).
  2. **Nonlinear device evaluation & port table (`core/dsp/Devices.*`):** Extract `safeExp`, `vcrit`, `pnjlim`, `currents()` (`L272-420`), and `limitOf`/`limitPort` (`L425-463`). Replace the 6-way port index-range arithmetic scattered across `DKCircuit.h:279-313` (`nBjtPorts`, `nTwoPorts`, `firstDiodePort`, `firstConductancePort`, `firstOtaPort`, `portA`, `portB`, `otaInputs`, `currentA`, `currentB`, `blockStart`, `blockSize`) and `DKCircuit.cpp:416,425-448` with a flat `PortMeta` array populated once in `prepare()` (holding `portA`, `portB`, `currentA`, `currentB`, `block`, `limit`, `shuntable`).
  3. **Setup/DC/continuation vs. hot step:** Separate cold-path assembly and continuation solvers (`stampSystem`, `buildBase`, `solveDc`, `solveShunted`, `solveFlip`, `L472-862`) from `newtonSolve`/`process` (`L865-986`), passing DC/shunt context explicitly instead of mutating hidden member flags (`charging`, `shunt`, `shuntToFlip`) that `currents()` implicitly reads.

**Why**
- Largest C++ file in the repository (988 L). Every new nonlinear component (JFET, diode, variable conductance, OTA — and upcoming `CompLab` opto/VCA/FET elements) forces edits across 8+ fragile `if (k < firstXPort())` ladders. Notably, `limitOf()` (`DKCircuit.cpp:425-448`) checks port ranges in a *different order* than `portA()`/`portB()` (`DKCircuit.h:287-302`), and `currents()` (`L416`) re-encodes shunt eligibility as a raw index predicate.
- Hidden solver mode flags (`charging`, `shunt`, `shuntToFlip`, `flipFrom`) make `solveDc`/`solveShunted`/`solveFlip` stateful and hard to reason about or test in isolation.

**Risk:** **High** — `newtonSolve` and `process` are the CPU bottleneck (Uni-Vibe/Small Stone run ~30% of a core at 96 kHz) and are guarded by bit-sensitive SPICE comparisons (`compare.py`) and instruction/iteration CI checks (`tools/bench.py --check`). Moving inner-loop helpers across translation units could inhibit inlining or shift floating-point contraction; hot-loop kernels (`addProducts`, `solveOne`, `limitPort`, device loops) must stay header-inline or in the same TU as `newtonSolve`/`process`.

**Size:** **L** (3–4 days, including full `compare.py` validation and `tools/bench.py --check` across all 17 models).

---

## 3. Decompose `core/plugin/TopBar.cpp` (719 L) & Unify Modal/UI Primitives Across `core/plugin/`

**What**
- Break `core/plugin/TopBar.cpp` (719 L) + `TopBar.h` (123 L) into single-purpose files:
  - Extract `PresetList` (`L22-107`), `ConfirmCopy` (`L110-149`), `SaveBox` (`L586-686`), and `Toast` (`L690-717`) into dedicated units (e.g. `PresetMenu.*`, `PresetDialogs.*`, `Toast.h`).
  - Keep `TopBar` focused on the 52 px bar; replace its `frame = 2; update();` throttle-bypass hack (4 sites: `TopBar.cpp:247, 273, 409, 415`) with an explicit `refreshNow()` method.
- Consolidate the duplicated UI primitives and divergent patterns across `core/plugin/`:
  - **Wrapped text layout:** Replace 4 separate `TextLayout` helpers (`About.cpp:12-19`, `SupportAsk.cpp:22-30`, `Tooltips.cpp:114-122`, `GutsPanel.cpp:103-107`) with one shared helper in `Theme.h`/UI utilities, and cache layouts instead of rebuilding them on every `paint()` (`About.cpp:98`, `SupportAsk.cpp:163`, `Tooltips.cpp:175,183` which also runs regex parsing twice per tooltip).
  - **Shared micro-primitives:** Extract one `WheelAccumulator` (duplicated verbatim between `TopBar.cpp:235-246` and `Controls.cpp:59-74`), one `dismissCallOut(Component*)` helper (5 sites across `TopBar.cpp` & `Settings.cpp:142`), one `"EDITED"` pill badge (`TopBar.cpp:560-567` & `GutsPanel.cpp:228-236`), one `textWidth()` helper (9 `GlyphArrangement::getStringWidth` sites), and unify `Screen.cpp`'s `paintSlider`/`paintSweep` track+glow dot.
  - **Design-system consistency:** Move `ComboBox`/`ScrollBar`/`Label` colours into `Look::Look()` (removing per-instance setup in `Settings.cpp:102-105`, `PedalEditor.cpp:49`, `GutsPanel.cpp:151-152`, `ExpressionSettings.cpp:12,15`); move stray magic colours (`BlindTest.cpp:10` `kCard`, `TopBar.cpp:14` `kBlindOn`, `Tooltips.cpp:18` `kBezel`/`kRing`/`kRule`) into `Theme.h`; delete duplicate `ui::kRaised` (`== kPanel`, `Theme.h:12,17`); use `ui::font()` everywhere (replacing direct `juce::FontOptions` in `ExpressionSettings.cpp`, `Screen.cpp`, `Tooltips.cpp`); and converge the 3 amber button painters (`Look.cpp`, `BlindTest.cpp`, `SupportAsk.cpp`) and 2 checkbox painters (`Look.cpp`, `SupportAsk.cpp`).

**Why**
- `TopBar.cpp` is the second-largest C++ file (719 L), packing 5 classes across custom immediate-mode hit-testing, scrollable popup menus, modal dialogs, and async `FileChooser` I/O.
- UI panels across `core/plugin/` show clear multi-author/AI drift: `BlindVeil` and `TopBar` use pure immediate-mode `Hit` enums while `SupportCard`/`AboutPanel`/`SettingsCallout`/`GutsPanel` use JUCE child widgets; `SupportCard` mixes value buttons with `unique_ptr<Button>` requiring `static_cast<Coffee&>` (`SupportAsk.cpp:137`); and `About.cpp`/`SupportAsk.cpp`/`GutsPanel.cpp`/`Settings.cpp` repeat hardcoded 10–15-term vertical pixel sums 2–3 times across constructor, `resized()`, and `paint()`.

**Risk:** **Low–Medium** — message-thread UI only, zero DSP/audio impact. Visually verifiable across all 3 labs using `editorshot` / `fuzzeditorshot` / `phaseeditorshot` PNG diffs (which capture `preset`, `menu`, `savebox`, `blind`, `settings`, `about`, `support`, `dev-*`, and `tip-*`).

**Size:** **M** (2–3 days).

---

## 4. Split `core/plugin/Presets.cpp` (495 L) & Eliminate 10 Hz `ValueTree` Churn

**What**
- Separate `core/plugin/Presets.cpp` (495 L) + `Presets.h` (111 L) into three clean modules:
  1. **`AppStorage` / `MakerSettings` (`L73-93`):** Extract `makerFolder()` and `makerSettings()` out of `Presets` so `PedalSetup.cpp` (`ExpressionPedal.settings`) and `SupportAsk.cpp` (`SupportAsk.settings`) stop `#include "Presets.h"` solely to open a `PropertiesFile`.
  2. **`PresetStore` (disk/XML/zip I/O, `L97-139, 230-286, 355-493`):** Isolate scanning, `readXml`/`write`, `freeName`, import/export, and deduplicate the 3× legal-filename collision resolution (`L363-364, 402-403, 442-443`) and 3× active-user-preset lookup guards (`L379-381, 392-395, 419-421`).
  3. **Sound snapshot + A/B slots (`L143-225, 290-353`):** Keep parameter/Guts capture, diff, and A/B switching focused. Unify the 4 copies of the `"dev"` `ValueTree` identifier (`LabProcessor.cpp:7`, `Presets.cpp:11`, `PartTweaks.cpp:4`, `DevTuning.cpp:6`) into a single constant.
- **Stop 10 Hz allocation churn:** `TopBar::update()` calls `presets.slot(active())` 10 times/second (`TopBar.cpp:201-203`), which calls `Presets::capture(true)` (`Presets.cpp:303`) — allocating a brand-new `ValueTree`, an `Array<RangedAudioParameter*>`, and `NamedValueSet` copies on every tick just to compute `s.edited`. Compare live parameter values directly against the slot's baseline (without building a throwaway `ValueTree`) or invalidate a cached `edited` flag on parameter/state changes.

**Why**
- `Presets` currently mixes unrelated infrastructure (`PropertiesFile` factory), filesystem/zip management, XML sanitization, sound serialization (via `friend class Presets` into `LabProcessor`), and A/B state management in one 495-line file.
- Continuous heap allocation at 10 Hz on the UI thread whenever any plugin editor is open is avoidable waste.

**Risk:** **Medium** — `.preset` XML files and saved DAW project `<ab>`/`<dev>` subtrees are backward-compatibility contracts (`docs/development.md`). All schemas must remain identical; round-trip unit/host tests should cover factory presets, user save/rename/delete, zip import/export, A/B flip, and Guts snapshots.

**Size:** **M** (2 days).

---

## 5. Fix Audio-Thread Safety, Threading Consistency, and Hot-Path Waste

**What**
- **Audio-thread host callback violation (`core/plugin/PedalSetup.cpp:79-84`):** In PhaseLab (`pedalKnob = 0`), `PedalSetup::readBlock()` runs inside `processBlock` and calls `knob->setValueNotifyingHost(...)` directly on the audio thread when MIDI CC or `Expression` moves the speed pedal, even though `PedalSetup::save()` right below it carefully defers `params::set(...)` to `AsyncUpdater`. Defer knob host notification via an atomic pending value + `AsyncUpdater` (and avoid firing `beginChangeGesture`/`setValueNotifyingHost`/`endChangeGesture` inside the processor constructor in `PedalSetup::recall()` at `L40-44`).
- **Learn-mode data race & 10 KB inline footprint (`core/plugin/PedalInput.h/.cpp`):** In `startLearn()` (`PedalInput.cpp:18-27`), setting `learnReset = true` then `learning = true` on the message thread lets `onController()` observe `learning == true` mid-block before `beginBlock()` clears `changes[]`/`lows[]`/`highs[]`. Fix with a state enum/handshake so `beginBlock()` clears before enabling learning; encapsulate the 15 public `std::atomic` fields with consistent acquire/release orderings, and allocate the 10 KB `16 * 128` learn arrays lazily (only while learning) instead of embedding them in every processor instance.
- **Hot-loop `std::log()` at 96–192 kHz (`plugins/phaselab/plugin/PluginProcessor.cpp:23,31`):** `sweepMeter.feed(circuit[0].sweepSignal())` runs on every oversampled sample, calling `std::log()` (`Phaser.cpp:375,377`) up to 192,000 times/sec for a 30 Hz UI meter. Decimate `sweepMeter.feed` to once per `kControlUpdateInterval` (8 samples) or once per host sample; also loop `c < active` instead of `c < 2` for `setMode()` on line 23.
- **Lifetime, locking, and header hygiene across `core/plugin/`:**
  - Guard `PedalEditor::showModelMenu()`'s async popup callback (`PedalEditor.cpp:369`) with `SafePointer<PedalEditor>` (currently captures raw `[this]`, unlike every other async callback in `PedalEditor.cpp` and `TopBar.cpp`).
  - Remove the mixed `juce::CriticalSection` + `std::mutex` in `core/plugin/UpdateCheck.h/.cpp` (use one primitive).
  - Replace raw `>` millisecond comparisons (`PedalEditor.cpp:337`, `GutsPanel.cpp:203`) with wrap-safe `now - started >= duration` matching `PedalEditor.cpp:388` and `TopBar.cpp:266`.
  - Remove `#include "PartText.h"` from `core/plugin/PartTweaks.h:16` (only needed in `.cpp`) and replace `<juce_gui_basics/juce_gui_basics.h>` in `core/plugin/PartText.h:5` with `<juce_core/juce_core.h>` so processor-side headers (`ModelLab.h`, `DevTuning.h`) stop transitively pulling in the entire JUCE GUI module.

**Why**
- Calling `setValueNotifyingHost()` from `processBlock()` violates VST3/AU/JUCE threading rules and risks deadlocks or assertions in strict DAW hosts.
- Raw `[this]` in `showModelMenu()` is a use-after-free if the host closes the editor while the model popup is open.
- Eliminating 192 kHz `std::log()` calls trims real CPU overhead on PhaseLab's two heaviest models (Uni-Vibe and Small Stone).

**Risk:** **Medium** — deferring `PedalSetup` knob notification changes timing slightly (verify `plugins/phaselab/tools/plugintest.cpp:159` pumps the message loop before reading `param(*fresh, "Speed")->getValue()`).

**Size:** **S–M** (1–2 days).

---

## 6. Decompose `core/plugin/PedalEditor.cpp` (463 L) & Share Lab Editor Scaffolding

**What**
- Slim down `core/plugin/PedalEditor.h/.cpp` (650 L total, 14 responsibilities, 11 `core/plugin/` header includes):
  - Move `GutsWindow` (`DocumentWindow`) and `FitIn` (scrollable callout wrapper) (`PedalEditor.cpp:17-73`) into a small `Popups.h/.cpp` helper.
  - Extract `SupportAsk` session-counting/overlay orchestration (`parentHierarchyChanged`/`askForSupport`/`closeSupport`, including the `dynamic_cast<TooltipWindow*>` z-order workaround at `L431-432`) into a small controller owned by the editor.
  - Replace `EditorShot.h`'s `dynamic_cast` child-walks (`TopBar*`, `BlindVeil*`, `TooltipWindow*`) and test-only public hooks (`PedalEditor.h:41-46`, `BlindTest.h:48-52`) with a narrow friend/test-access surface.
  - Separate `Art.cpp:92-195`'s 103-line procedural masking-tape + handwritten `"N/A"` renderer (`tapedControl`, currently using slow per-pixel `getPixelAt`/`setPixelAt`) from `Layer` image loading into `TapeArt.h/.cpp` (and use `BitmapData` like `Layer::frame()` does).
- Move duplicated lab editor boilerplate up into `PedalEditor` (or a `ModelEditor` subclass for `ModelLab` labs):
  - Derive `modelNames`, `modelIndex()`, and `chooseModel()` directly from `LabProcessor` (`labModels()`, `modelId()`, `selectModel()`), removing all 3 identical overrides (`WahLabEditor`, `FuzzLabEditor`, `PhaseLabEditor`) and `wah::models::indexOf()`.
  - Add a shared `KnobDef` + `addKnobs(span)` helper and `addExpressionPedal()` helper (deduplicated between `WahLabEditor:78-86` and `PhaseLabEditor:50-60`), plus a shared display-slider helper unifying `FuzzLabEditor`'s `tone` and `WahLabEditor`'s `extraKnob` (fixing WahLab's hardcoded `0.5` reset default, missing drag repaint, and hover bleed).
  - Share `FuzzLabEditor`/`PhaseLabEditor`'s `createGutsPanel` wrapper, `controlMoved()`, `displayRows()`, and `paintDisplay()` frame (`~60 L` overlap).

**Why**
- `PedalEditor` is the central coupling point of every plugin; every new cross-lab feature gets tacked onto it, while each lab editor still repeats 60–100 lines of identical knob tables, model-index forwarding, display framing, and Guts wiring. Reducing this boilerplate directly streamlines adding `CompLab` and future labs.

**Risk:** **Low–Medium** — UI-only; verified by all three `editorshot` PNG suites and `plugintest` `checkEditor`.

**Size:** **M** (2–3 days).

---

## 7. Deduplicate `plugins/*/tools/` (`plugintest`, `*tool`, `editorshot`) & `plugins/*/CMakeLists.txt`

**What**
- **Host test suites (`plugins/*/tools/plugintest.cpp`, 1,009 L total):**
  - Move the verbatim `withModel()`, `render()`, `prepare()` helpers (`fuzzlab:20-53`, `phaselab:21-54` — including the copied wrong comment `// returns channel 0`), the `{44100,48000,96000} × {37,512}` robustness/CPU sweep (~34 L × 3), bypass latency test (13 L × 2), and `devCheck` XML round-trip (~25 L × 2 + 53 L) into `core/tools/PluginTest.h`.
  - Break `plugins/wahlab/tools/plugintest.cpp`'s 480-line `main()` into named test functions and replace its 23 raw `param(*plugin, ...)->setValueNotifyingHost(...)` calls with `plugintest::set()`.
  - Close test-coverage gaps: add full state save/restore round-trip and `Output` gain checks to FuzzLab/PhaseLab, and Expression range/invert/`ExpressionPedal.settings` checks to PhaseLab; tighten PhaseLab's `devCheck` (`L231`) to verify exact persisted part values like FuzzLab (`L166-170`).
- **Offline CLI tools (`wahtool.cpp` 298 L, `fuzztool.cpp` 174 L, `phasetool.cpp` 367 L):**
  - Move the duplicated `benchmark()` loop (`wahtool:233-247`, `fuzztool:99-113`, `phasetool:273-287`) into `core/tools/Bench.h`.
  - Add shared `core/tools/` helpers for `--model` / `nocomp` CLI parsing (fixing the bug in all three tools where passing `nocomp` without `<out.csv>` silently writes a file literally named `"nocomp"`), `tran()` sine-to-CSV runner (checking `fopen` for `nullptr` at all 6 sites), WAV `render()`, and `loudness()`.
  - Add `loudness` to `fuzztool.cpp` so FuzzLab's `levelTrimDb` uses the same ITU-R BS.1770 plucked-riff calibration as WahLab and PhaseLab instead of ad-hoc 220 Hz sines, and disambiguate `wahtool`'s overloaded `response` subcommand (`wahtool.cpp:274` vs `278`).
- **`editorshot.cpp` & `CMakeLists.txt`:**
  - Let `EditorShot.h` call `PedalEditor::createGuts()` directly (removing `FuzzLabEditor::createGutsPanel`, `PhaseLabEditor::createGutsPanel`, and `wahlab/tools/editorshot.cpp:9,32`'s direct `DevPanel` instantiation) and factor the shared 18-line startup/teardown wrapper.
  - Add `pedallab_add_dsp()` and fold the 11 identical `juce_add_plugin(...)` arguments into `CMakeLists.txt`, removing ~100 duplicated lines across the 3 `plugins/*/CMakeLists.txt` files. Align WahLab's unprefixed `plugintest`/`editorshot` target names (or keep aliases, updating `.github/workflows/build.yml:53,59`).

**Why**
- `fuzzlab` and `phaselab` `plugintest.cpp` are 61% verbatim duplicates, and all three labs' tools/CMake files copy ~350+ lines of infrastructure that has silently drifted in coverage, CLI behavior, and loudness calibration.

**Risk:** **Low** — offline tools, test hosts, and build scripts only; zero impact on shipped plugin binaries (update `.github/workflows/build.yml` and `tools/bench.py` if renaming WahLab's test targets).

**Size:** **M** (2–3 days).

---

## 8. Extract Shared DSP Model/Engine Primitives into `core/dsp/` & Clean Model Quirks

**What**
- **Shared DSP scaffolding (`core/dsp/`):**
  - Promote identical model/engine types into `core/dsp/`: `KnobSpec` (`FuzzModel.h:25-30`, `PhaseModel.h:46-51`), `BiasPoint` (`Fuzz.h:26-29`, `Phaser.h:34-37`), `EngineConfig<PartValues>` (`WahConfig`/`FuzzConfig`/`PhaserConfig`), `defaultParts()`/`numParts()` helpers (identical in all 3 `*Model.h`), `models::find()` helper (identical in all 3 `Models.cpp`), and a `addPedalHarness()` helper (signal source + `addGuitar` + 1 MΩ `kAmpLoad` + `addOutput` + `DiCompensation`).
  - Centralize thermal voltage `kVt = 0.0258646` (currently hardcoded 6× across `DKCircuit.h` and `Transistors.h`) and use `std::numbers::pi` consistently (currently written 4 different ways across `OpAmp.h:31`, `Source.cpp:9`, `Transistors.h:16`, `Icons.h:128`).
  - Add `addRheostatToA()` to `core/dsp/Pot.h` and replace the 4 PhaseLab models that currently allocate a **dummy floating `lug` node + full `addPot()`** (`Phase45.cpp:95,105`, `Phase90.cpp:94,103`, `SmallStone.cpp:156,160`, `Tremulator.cpp:95,104`) as well as `Octavia.cpp:49`'s manual `Pot{.wiperToA=...}`.
- **Model & engine cleanups:**
  - Make `WahModel::pedalToPot` (`WahModel.h:101-104`) call `pedal::taper()`, use `pedal::addTrimmer` in `BadHorsie2.cpp:104-105`, and align `Wah::prepare` pot-preservation semantics with `Fuzz`/`Phaser`.
  - Share the identical 20-element Cry Baby circuit between `GCB95.cpp:12-39` and `V847.cpp:12-40` (differs in only 2 resistor values: `R7`/`R4` and `R16`/`R5`), share `addBiasLine` between `Phase45.cpp`/`Phase90.cpp`, and replace raw `parts[0..5]` magic indices in FuzzLab's 5 model files with named `enum`s matching PhaseLab and WahLab.
  - Shrink `phase::kMaxStages` (`PhaseModel.h:56`) from `6` to `2` (or `3`): every `Phaser` currently allocates 6 `Stage` structs (`DKCircuit` + arrays) per channel even though Uni-Vibe uses 2 and the other 4 models use 1. Optionally split `Phaser::Builder` (`Phaser.cpp:27-119`, 93 L) out of `Phaser.cpp` (434 L).

**Why**
- Cuts ~180+ lines of duplicated DSP boilerplate, eliminates 1 wasted MNA node and 1 wasted Woodbury variable resistor in 4 PhaseLab LFO circuits, trims unused `Stage` memory in every `Phaser` instance by ~67%, and makes adding new circuit models cleaner and less error-prone.

**Risk:** **Medium** — changing netlists (removing the floating `lug` node in PhaseLab LFOs or factoring Cry Baby core) alters MNA matrix size/ordering and must be verified with `plugins/*/reference/compare.py` and `tools/bench.py --check`.

**Size:** **M** (2 days).

---

## 9. Consolidate SPICE Validation Scripts & Modularize `core/assets/pedal/pedal.py` (1,733 L)

**What**
- **Shared Python SPICE validation library (`tools/spice_ref.py`):**
  - Extract the boilerplate duplicated across `plugins/{wahlab,fuzzlab,phaselab}/reference/compare.py` (847 L total) + `run_sweep.py`/`fit_gcb95.py`/`measured.py`: lazy `ngspice` lookup (stop invoking `tools/get-ngspice.sh` at module import time, and let `get-ngspice.sh` check `command -v ngspice` first), tolerance-fallback runner (standardizing PhaseLab's `"source stepping failed"` check), `out_dir()`, `harmonics()` (fixing `wahlab/reference/compare.py:113-120`'s drifted `int`-rounded, non-DC-subtracted copy), transient RMS + 3-period overlay plot loop, shared `GUITAR`/`LINE`/`taper()` definitions, and CLI model selection.
  - Deduplicate `CASES["fuzzface_si"]` / `CASES["fuzzface_ge"]` in `fuzzlab/reference/compare.py:108-133` (13 verbatim lines) and the 3 copies of the AC ngspice runner inside `wahlab/reference/{run_sweep,fit_gcb95,measured}.py`.
- **Modularize `core/assets/pedal/pedal.py` (1,733 L — largest file in the repo):**
  - Split its 6 subsystems into focused modules under `core/assets/pedal/` (`layout.py`, `materials.py`, `geometry.py`, `controls.py`, `render.py`) and break up the 197-line `art()` function (`L1462-1658`).
  - Refactor `mat_rubber()` (`L346-414`) to use `class Nodes` instead of redefining verbatim copies of `Nodes.mix`/`Nodes.remap`; cache shared materials in `knob()`/`toggle()`/`guitar_cable()`/`footswitch()` instead of creating duplicate Blender materials per control (e.g., 26 duplicate materials for WahLab's 13 knobs); replace `fuzzlab/assets/pedal/build_pedal.py:41-51`'s manual brushed-nickel shader with `brushed_grain()`; share `switch_plate()` scaffolding between FuzzLab and PhaseLab; deduplicate `feather()`/`crop_patch()` (`L1341-1382`); remove WahLab-specific leaks (`L = 250*mm` in `stage()`, `MODEL_STEPS = 6`, `MARGIN`); and wrap `open()` calls (`L1407,1409,1475`) in `with` blocks.
- **Bench tooling hygiene (`tools/bench.py` & `tools/bench-report.html`):**
  - Make `bench.py --report` skip `build()` and binary execution (`L330-332`), stop hardcoding `taskset -c 2` (`L114`, breaks on ≤2-core machines), and pass lab/palette/rate metadata from `bench.py` into `bench-report.html` instead of duplicating it in 3 places.

**Why**
- `pedal.py` is 1,733 lines and grows every time a new lab adds physical hardware; meanwhile the 3 Python SPICE suites have already drifted in how they measure harmonics, AC RMS error, and ngspice convergence failures.

**Risk:** **Low–Medium** — zero impact on C++ plugin runtime. Note that modifying `core/assets/pedal/pedal.py` invalidates the sha256 input hashes checked by `Art.cmake`, causing CMake staleness warnings until release art is re-rendered; best timed alongside the PhaseLab/FuzzLab art updates already planned in `TODO.md`.

**Size:** **M–L** (2–4 days; splits cleanly into SPICE/bench Python PR [S] and `pedal.py` modularization PR [M]).

---

## 10. Prune Verified Dead Code, Over-Exposed APIs, Unused Scaffolding & Stale Docs

**What** (every symbol below verified via repo-wide grep across `core/`, `plugins/`, `tools/`, and all `manifest.json` files)
- **Dead code in `core/`:**
  - `core/plugin/Art.h:36-37`, `Art.cpp:43,53-66`: `ui::Layer::fixedCapRadius`, `capReference`, and the 12-line cap-compositing branch (0 manifests use `fixedCapRadius`).
  - `core/dsp/DKCircuit.h:132,156,172`: `addPjf()` (keep only if intentionally reserved for `CompLab`), `inductorNodes()`, `numOutputs()`.
  - `core/dsp/Optics.h:78,118`: `Photocell::ohms()`, `VactrolCell::ohms()`.
  - `core/plugin/UpdateCheck.h:19`, `Settings.cpp:145-152`: unused UI distinction for `State::failed`/`State::upToDate` + stale comments (`UpdateCheck.h:4`, `Settings.h:60`).
  - Unused `file` parameter on `ui::loadManifest()` (`Art.h:16`), discarded return values on `PedalEditor::addKnob`/`addToggle`/`addSwitch` (`PedalEditor.h:95-100`), internal-only protected methods (`openGuts`, `barHeight`, `artTransform`, `toScreen(Rectangle<int>)`), and redundant `#include`s (`TopBar.h:10`, `PartTweaks.h:16`, `wahlab/PluginProcessor.h:4,6`, `DevTuning.h:8`).
- **Dead code & leftover scaffolding in `plugins/`:**
  - 12 zero-caller public DSP methods/constants: `Fuzz::positions()`, `Fuzz::model()`, `Phaser::positions()`, `Phaser::mode()`, `Phaser::numControls()`, `Phaser::control()`, `Phaser::lfoOutput()`, `Phaser::model()`, `AudioPath::stage()`, `phase::kSpeed`, discarded `AudioPath::addOta()` return value, and public visibility of `Wah::setVoicing()`.
  - `WahModel::rangeMin` (`WahModel.h:80`): always `-12.0` on all 6 wah models (dead limit check in `Wah.cpp:97`, `PluginProcessor.cpp:248`, `wahtool.cpp:160,179`).
  - `option(WAHLAB_LTO ...)` (`plugins/wahlab/CMakeLists.txt:54-60`): WahLab-only option whose own comment notes it *"gains nothing measurable here"*.
  - Wrap internal-only helpers in `core/tools/{Bench,EditorShot,Loudness,PluginTest,Wav}.h` in `namespace detail`.
- **Dead code in Python/HTML & stale docs:**
  - `plugins/fuzzlab/assets/pedal/build_pedal.py:6` unused `import bpy`; `plugins/wahlab/assets/pedal/rocker.py:28,33-35,100` unused `t` and dead `SLOPE = 0.0` / `base_top(y)`; `pedal.py` dead `surface=z` (`L1117`), `prints = smudge` (`L280`), tautological ternary (`L626`), dead `"flute_cut"`/`"Sphere"` filters (`L1364`), overwritten `workbench()` settings (`L1708,1718`), unused `controls` (`L1672`).
  - Duplicate `.mini` CSS selector in `tools/bench-report.html:62-63`.
  - Misplaced/stale comments (`PluginTest.h:75`, `ModelLab.h:7-9`, `ExpressionSettings.h:2`, `Theme.h:1`, `wahlab/dsp/models/Models.h:1`, `tools/collect-licenses.sh:2`, pre-monorepo `uv run reference/...` paths in `wahlab/reference/*.py`), plus archive or remove orphaned `plugins/wahlab/reference/livespice_net.py`.

**Why**
- Fast, high-clarity cleanup that trims misleading dead branches, contradictory comments (a major cause of AI agents making wrong assumptions on future edits), and unnecessary headers without altering behavior.

**Risk:** **Low** — every item is verified unused repo-wide (confirm only whether `DKCircuit::addPjf` or `WahModel::rangeMin` are intentionally kept for planned models).

**Size:** **S** (0.5–1 day).
