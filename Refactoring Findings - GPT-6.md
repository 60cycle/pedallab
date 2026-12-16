# Refactoring findings — PedalLab

**GPT-6 · 16 December 2026 · revision `5f7590c`**

Start with the shared plugin tests, then use them to protect the audio and preset changes. The clearest runtime risk is a host sending more samples than the plugin prepared for. The clearest maintenance cost is that copies of the same test already enforce different guarantees.

I reviewed the three labs, shared DSP and JUCE code, build definitions, host tests, command-line tools and reference scripts. This was a static review. I did not run builds, audio tests, benchmarks or renders. The ranking weighs impact across labs, evidence of drift, and effort. Differences are attributed to code paths, since the source alone cannot establish which assistant wrote them.

**Risk** estimates the chance and impact of a regression during the refactor. **Size** estimates one engineer's time, including focused tests and review. Each row links to the evidence and a way to verify the change.

| Rank | Refactor | Risk | Size |
|---:|---|---|---:|
| 1 | [Share plugin test scenarios](#1-share-plugin-test-scenarios) | Low | 1–2 days |
| 2 | [Give all processors one audio block policy](#2-give-all-processors-one-audio-block-policy) | High | 3–5 days |
| 3 | [Separate preset files, sound state and A/B](#3-separate-preset-files-sound-state-and-ab) | High | 3–5 days |
| 4 | [Split DKCircuit along numerical boundaries](#4-split-dkcircuit-along-numerical-boundaries) | High | 3–5 days |
| 5 | [Share Guts part handling](#5-share-guts-part-handling) | Medium | 2–3 days |
| 6 | [Move preset interactions out of TopBar](#6-move-preset-interactions-out-of-topbar) | Medium | 2–3 days |
| 7 | [Share SPICE comparison math](#7-share-spice-comparison-math) | Medium | 1–2 days |
| 8 | [Share transient rendering and CSV output](#8-share-transient-rendering-and-csv-output) | Low | ½–1 day |
| 9 | [Consolidate editor control bindings](#9-consolidate-editor-control-bindings) | Low | 1–2 days |
| 10 | [Remove unused DSP state and review uncalled APIs](#10-remove-unused-dsp-state-and-review-uncalled-apis) | Low for private state | ½ day |

## 1. Share plugin test scenarios

**What.** Extend [PluginTest.h](core/tools/PluginTest.h) with helpers for restoring a model, rendering a tone, exercising the rate and block-size combinations, and checking delayed bypass. Pass each lab's automation and expected output into the shared tests. Keep the speed pedal, auto-wah and fuzz cleanup cases local.

**Why.** [FuzzLab](plugins/fuzzlab/tools/plugintest.cpp#L22) and [PhaseLab](plugins/phaselab/tools/plugintest.cpp#L23) duplicate `withModel`, `render` and `prepare`. [WahLab](plugins/wahlab/tools/plugintest.cpp#L83) repeats the same 37/512-sample stress loop. The copies have drifted. [FuzzLab checks every saved part value](plugins/fuzzlab/tools/plugintest.cpp#L165), while [PhaseLab checks only that the model node exists](plugins/phaselab/tools/plugintest.cpp#L229) before comparing audio. A missing unchanged part could pass PhaseLab today and change the sound after a future default update.

**Risk and check.** Preserve WahLab's dB input conversion and first-block MIDI, PhaseLab's LV2 warm-up, and each lab's test duration. Run all three hosts against VST3 and Linux LV2. Verify the shared state check fails when one expected part is absent.

## 2. Give all processors one audio block policy

**What.** Extract the common block handling from [ModelLab](core/plugin/ModelLab.h#L55) and [WahLabProcessor](plugins/wahlab/plugin/PluginProcessor.cpp#L158). Keep one prepared capacity for dry audio, oversampling and automation scratch space. Process oversized callbacks in bounded views, reading MIDI once per host block. Keep WahLab's envelope and drive compensation, FuzzLab's DC blocker and PhaseLab's sweep meter in their lab-specific paths.

**Why.** [Bypass](core/plugin/Bypass.h#L32) and [AutoWah](plugins/wahlab/plugin/AutoWah.h#L24) can allocate during processing. [StereoCircuit](core/plugin/StereoCircuit.h#L28) initializes JUCE oversampling for the prepared maximum and [passes the whole block through](core/plugin/StereoCircuit.h#L55). Growing the other buffers leaves this limit in place. The local JUCE implementation asserts that the input fits. This is a credible failure path for oversized callbacks, with no crash reproduced in this review.

**Risk and check.** Chunk boundaries can change the eight-sample control cadence, stereo optimization and bypass timing. Prepare for 37 samples, process 512, and compare with an instance prepared for 512 receiving the same input. Check allocations, mono-to-stereo transitions, both quality levels, latency and MIDI. Keep ordinary blocks sample-identical.

## 3. Separate preset files, sound state and A/B

**What.** Keep `Presets` as the entry point. Extract a file store for discovery, naming, XML and ZIP operations, and a sound-state helper for capture, apply and comparison. Leave slot transitions and host notifications together. Give shared application settings their own home so [PedalSetup](core/plugin/PedalSetup.cpp#L13) and [SupportAsk](core/plugin/SupportAsk.cpp#L17) can use them independently.

**Why.** The 495 lines of [Presets.cpp](core/plugin/Presets.cpp#L50) mix [sound rules](core/plugin/Presets.cpp#L143), [serialization](core/plugin/Presets.cpp#L230), [slot state](core/plugin/Presets.cpp#L290) and [file operations](core/plugin/Presets.cpp#L355). Save-as, rename and import each choose legal filenames and handle collisions. Rename also updates both slot baselines. A file change can therefore alter what the editor marks as edited.

**Risk and check.** First add sandboxed round trips using existing preset and project XML. Verify optional SOURCE/DRIVE, playing controls, factory defaults, Guts values after defaults change, duplicate names on import, and both slots after rename, delete and project reload. Preserve the [documented format](docs/development.md#L161) and `PEDALLAB_HOME` isolation.

## 4. Split DKCircuit along numerical boundaries

**What.** Start by moving dense linear algebra beside [Dense.h](core/dsp/Dense.h). Then separate matrix assembly and DC initialization from device evaluation and transient solving. Keep `DKCircuit` as the public interface and owner of preallocated state. Move one group at a time, keeping frequently inlined helpers with their callers.

**Why.** [DKCircuit.cpp](core/dsp/DKCircuit.cpp#L14) spans 988 lines. [Device currents and limits](core/dsp/DKCircuit.cpp#L249), [matrix stamping and updates](core/dsp/DKCircuit.cpp#L465), [DC solving](core/dsp/DKCircuit.cpp#L702), [convergence recovery](core/dsp/DKCircuit.cpp#L782) and [sample processing](core/dsp/DKCircuit.cpp#L956) change for different reasons. Adding a device also requires keeping the [port layout](core/dsp/DKCircuit.h#L275) consistent with the Jacobian and solver.

**Risk and check.** Retain the specialized single-right-hand-side `solveOne`, summation order, charge history and fallback sequence. Compare identical-input renders and all three SPICE reports before and after each move. Run `python3 tools/bench.py --check` for iterations and fallbacks, then compare CPU separately. Pay particular attention to Small Stone LFO flips and moving wah inductance.

## 5. Share Guts part handling

**What.** Put fixed-array counting and default extraction beside [PartSpec](core/dsp/Parts.h). Share the keyed read, clamp, write and 250 ms settle logic between [PartTweaks](core/plugin/PartTweaks.cpp#L8) and [DevTuning](plugins/wahlab/plugin/DevTuning.cpp#L35). Keep WahLab's live travel updates, derived taper and background measurements local.

**Why.** [FuzzModel](plugins/fuzzlab/dsp/FuzzModel.h#L77), [PhaseModel](plugins/phaselab/dsp/PhaseModel.h#L177) and [WahModel](plugins/wahlab/dsp/WahModel.h#L90) implement the same default and count rules. WahLab already uses `PartTweaks::savedIn`, then duplicates range handling and rewrites the entire model node. There is also redundant work in [ModelLab](core/plugin/ModelLab.h#L169). A settled part change measures bias, then `configure()` calls `setActive()`, which [measures it again](core/plugin/ModelLab.h#L238).

**Risk and check.** Preserve stable part keys and the distinction between absent overrides and explicit values. Test out-of-range values, reset, a Bad Horsie taper derived from changed LDR values, and switching models during a pending measurement. Count one bias measurement per settled rebuild.

## 6. Move preset interactions out of TopBar

**What.** Leave layout, hit testing, painting and A/B controls in the bar. Move the preset list and menu actions into a preset menu component that owns the chooser and pending selection. Move the save and copy callouts and toast into focused components. Give immediate refresh a named method.

**Why.** The 719 lines of [TopBar.cpp](core/plugin/TopBar.cpp#L22) include two components before the bar begins, [async menu and file actions](core/plugin/TopBar.cpp#L335), [painting](core/plugin/TopBar.cpp#L473), [SaveBox](core/plugin/TopBar.cpp#L586) and [Toast](core/plugin/TopBar.cpp#L690). Four action paths set `frame = 2` because [update](core/plugin/TopBar.cpp#L200) polls every third frame. That couples user actions to a timer detail.

**Risk and check.** Preserve `SafePointer` guards and the menu's look-and-feel lifetime. Use [shootPresets](core/tools/EditorShot.h#L111) for screenshot comparisons. Also close the editor while a chooser is open, dismiss and reopen the menu, and enter blind mode during a pending copy.

## 7. Share SPICE comparison math

**What.** Extract time alignment, windowing, harmonic levels and normalized RMS error into a small Python module. Pass the sample rate and measurement choices explicitly. Keep circuit decks, trial cases and solver retry tolerances with each lab.

**Why.** [FuzzLab](plugins/fuzzlab/reference/compare.py#L95) and [PhaseLab](plugins/phaselab/reference/compare.py#L219) have identical harmonic functions. [WahLab](plugins/wahlab/reference/compare.py#L113) rounds the period first and leaves DC in the signal. Its RMS denominator also includes DC, while the other two use the AC component. These choices affect how validation numbers can be compared. WahLab's current tones divide 96 kHz evenly, so the rounding difference alone does not establish an error today.

**Risk and check.** Preserve the current results first. Compare all tracked `validation.txt` reports and test a synthetic tone with a DC offset and a non-integer samples-per-period ratio. Review any later change to the measurement definition separately from the extraction.

## 8. Share transient rendering and CSV output

**What.** Add a checked CSV writer and a sine-rendering helper under `core/tools`. Each tool supplies a prepared engine and how to read its iteration count. Reuse the writer for response and LFO exports.

**Why.** [fuzztool](plugins/fuzzlab/tools/fuzztool.cpp#L56), [phasetool](plugins/phaselab/tools/phasetool.cpp#L176) and [wahtool](plugins/wahlab/tools/wahtool.cpp#L99) repeat the same sample loop and `t,vin,vout` formatting. All three pass the result of `fopen` directly to `fprintf`. A missing output directory can therefore cause a crash instead of a useful diagnostic.

**Risk and check.** Preserve column names, numeric precision, existing arguments and the Newton summaries parsed by the Python scripts. Compare representative CSVs byte for byte and require a nonzero exit with a clear error for an unwritable destination.

## 9. Consolidate editor control bindings

**What.** Add a shared knob description with a default drag distance to [PedalEditor](core/plugin/PedalEditor.h#L91). Add helpers for attaching treadles and display sliders. Let each editor supply artwork bounds, frame selection, tooltips and model visibility.

**Why.** [FuzzLab](plugins/fuzzlab/plugin/PluginEditor.cpp#L8) and [PhaseLab](plugins/phaselab/plugin/PluginEditor.cpp#L9) declare the same `KnobArt`. [WahLab](plugins/wahlab/plugin/PluginEditor.cpp#L11) adds drag sensitivity. PhaseLab and WahLab repeat the vertical pedal setup. FuzzLab derives Tone's double-click reset from its parameter, while WahLab hard-codes Contour's [current default](plugins/wahlab/plugin/Parameters.cpp#L46) again in the editor.

**Risk and check.** Keep attachment lifetimes explicit and preserve WahLab's effective pedal position during auto-wah. Compare all three editor shots, then test double-click reset, automation, pedal hit areas, and switching to a model without the extra knob.

## 10. Remove unused DSP state and review uncalled APIs

**What.** Remove the private [Branch::variable](core/dsp/DKCircuit.h#L183) field and adjust the resistor, source and output initializers. Keep the `addResistor` argument. It still populates [variableIds](core/dsp/DKCircuit.cpp#L164), which drives [matrix updates](core/dsp/DKCircuit.cpp#L658).

**Why.** The field is written but never read. A repository-wide caller search also found no uses of [DKCircuit::inductorNodes and numOutputs](core/dsp/DKCircuit.h#L156), [Phaser::numControls and lfoOutput](plugins/phaselab/dsp/Phaser.h#L77), or the `positions()` getters in [Fuzz](plugins/fuzzlab/dsp/Fuzz.h#L50) and [Phaser](plugins/phaselab/dsp/Phaser.h#L67). These public methods are candidates for review. External callers remain possible.

**Risk and check.** The private cleanup is small. Removing public methods carries source compatibility risk, so confirm the intended DSP interface first. Keep capabilities such as [addPjf](core/dsp/DKCircuit.cpp#L206) if they are intentional simulator features. Rebuild the DSP-only and plugin configurations and run the moving-control tests.
