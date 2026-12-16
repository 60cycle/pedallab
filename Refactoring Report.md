# Refactoring report

What was done on 2026-12-16 from the plan in [Refactoring Findings.md](Refactoring%20Findings.md),
starting at `5f7590c`. Each step had its own branch, was checked, and was merged into main with
`--no-ff`. Nothing was pushed. The plan's sections hold the details of each step; what is still to
do is in [Refactoring Leftovers.md](Refactoring%20Leftovers.md).

## How it was checked

- **DSP changes:** a temporary patch to `Bench.h` (never committed) hashed every output sample:
  every model at both rates, in six variants (single coil, line, humbucker, the two pickups
  without DI compensation, every Guts part at +10 %), 204 runs. Each DSP change matched main bit
  for bit, with the same Newton iterations and fallbacks. `tools/bench.py --check` passed.
- **Plugin changes:** a scratch host (renderhash) hashed every sample the built plugins play, each
  model at several rates and block sizes, with automation, CC 11 and Guts values. Every lab's
  plugintest ran on the VST3 and the LV2. editorshot's 122 shots were compared pixel by pixel
  with main's.
- **Tools and scripts:** every command's CSV, WAV and stdout was compared byte for byte. The
  SPICE scripts were checked on all 85 reports.
- **Art:** a dump of the whole Blender scene at every render call of each lab's release art, with
  the renders stubbed out, plus the preview renders' pixels.

The known false alarms (meters, the blind shots' random slot, plugintest's CPU %, WahLab LV2's
200 Hz level) are listed at the top of the plan.

## Fixes

| Fix | Merge |
|---|---|
| 1. WahLab sets the model on a restore that comes before `prepareToPlay` | `c77aade` |
| 2. WahLab falls back to the model's own parts when there is no DC operating point | `c77aade` |
| 3. Oversized LV2 blocks run in pieces (they overran the oversampler), with a test | `c77aade` |
| 4. The tools check every `fopen` and parse `nocomp` properly | `c77aade` |
| 5. WahLab's parameters carry their unit once; the display shows units and the short source name | `c77aade` |
| 6. The model menu uses the editor's look, and editorshot shoots it | `c77aade` |
| 7. LV2 hosts are told the pedal setup a new instance recalls (found by refactor 1's tests) | `753a1d1` |

## Refactors

| # | What | Merge |
|---|---|---|
| 1 | Shared plugintest scenarios, plus tests for Guts values, the pedal and the state | `bba303f` |
| 1b | `pedaltest`: Learn, Invert and Reset on a stand-in lab (no host reaches them); in CI | `451e635` |
| 2 | WahLab on the shared processor (`CircuitLab`) and the shared Guts storage and rows | `f656989`, `4183b3e`, `6c7a2bd` |
| 3 | One name and one key for the Guts: `"guts"` in the state and the presets | `afc6f1f` |
| 4 | The labs' editor scaffolding in `PedalEditor`: knobs, treadles, display frame and sliders | `0c115df` |
| 5 | Model and engine boilerplate in `core/dsp`: `Model.h`, `Parts.h`, `EngineConfig`, `InputStage` | `808ac74` |
| 6 | `Presets.cpp` split into `Sounds`, `AbSlots` and `Presets`; `presettest` (new, in CI) | `c99431d` |
| 7 | `TopBar.cpp` split into the bar, `PresetMenu`, `Dialogs` and `Toast`; Look owns the colours | `7f3737c` |
| 8 | The engine tools share one transient runner, bench driver and `--model` parser | `a65f507` |
| 9 | One ngspice runner (`core/spice/ngspice.py`) that rejects runs needing source stepping | `44b4ae6` |
| 10 | `pedal.py` split into a package, one module per job; each material made once a scene | `cded5a6` |
| 11 | DKCircuit's dense solvers in `Dense.h` | `8481185` |

## Cleanups

| What | Merge |
|---|---|
| Dead DSP members removed; the bias measured only when the model or the parts change; `kSpeed` | `569996c` |
| The art fallbacks removed; UpdateCheck tidied; tooltips to the front by name; wrap-safe timers | `ec72f68` |
| `pedallab_add_engine()`; WahLab's test tools renamed; `bench.py` and its report page; no `WAHLAB_LTO` | `a24bbfa` |

## What changed on purpose

Everything else behaves exactly as before. These changes are deliberate:
- **Saved format:** the Guts key is `"guts"`, with no reader for the old `"dev"` (nothing has
  been released).
- **WahLab:**
  - It saves what the pedal input worked out before a rebuild, as the other labs did.
  - A Guts value reaches its tuned model (taper, peak table) with the rebuild, not 250 ms before
    the circuit has it.
  - The value of a control being turned shows at the other labs' text sizes (24/32, was 22/30).
- **All labs:**
  - The display sliders repaint the display on every move and at a drag's start and end.
  - The save box's name is in the right font and colour (it started white, in JUCE's font).
  - FuzzLab and PhaseLab no longer re-measure the Guts bias on a Source or Quality change.
- **Tools:**
  - A write that fails (a full disk) ends a tool with "cannot write <path>" and exit 1.
  - `wahtool tran` prints the mean iterations too.
  - wahtool's peak table is the `curves` command; `response` is the frequency response only.
  - An unknown model id in a SPICE script exits without fetching ngspice.
- **Build:**
  - WahLab's test tools are `wahplugintest` and `waheditorshot`.
  - `bench.py --report` builds nothing.
  - taskset falls back to the machine's last core where there is no core 2.
- **Speed:** 0.3 to 1.6 % fewer instructions per sample in every model, after the dense solvers
  moved (the compiler inlines them differently). You recorded it in `f1cd007`.

## Found along the way

- **The tracked SPICE reports were stale**, from engine changes made before the refactors. The
  Tremulator's LFO rate at SPEED 0.75 moved from 4.029 to 4.026 Hz (SPICE 4.028), and six wah
  plots changed. They were regenerated in a commit of their own, `397c3ce`.
- **FuzzLab's switch-plate grip** gets different normals on every Blender run, so two renders of
  the same code differ slightly over it.
- **The greybox preview** gives the materials named `chrome.001` and `rubber.001` the default tone.
- **CI's download leaves out PhaseLab.**
- **The bench report's charts** cut off the left of their axis labels.

The last four are open; see the leftovers file.

## Numbers

- 19 merges into main, the ones in the tables above.
- 164 files changed since `5f7590c`: 8,091 lines added, 5,439 removed. That includes the new tests
  (`pedaltest`, `presettest`, the shared plugintest scenarios), the plan, and your own commits
  since (the bench records, a TODO entry).
- New in CI: `pedaltest` and `presettest`.
