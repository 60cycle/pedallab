# Refactoring leftovers

Everything still open after the refactoring of 2026-12-16 (see
[Refactoring Report.md](Refactoring%20Report.md) for what was done, and
[Refactoring Findings.md](Refactoring%20Findings.md) for the details of each item).

## To do now

- [ ] **Re-render the release art of all three labs** (the plan's 10b). The `pedal.py` split
  changed what the art is made from, so the build warns that it is out of date. The images should
  come out the same, but for FuzzLab's grip (see below). The previews are already done.
  ```sh
  blender -b -P plugins/wahlab/assets/pedal/build_pedal.py -- art release
  blender -b -P plugins/fuzzlab/assets/pedal/build_pedal.py -- art release
  blender -b -P plugins/phaselab/assets/pedal/build_pedal.py -- art release
  ```
- [x] **Delete the old WahLab test binaries** in every build folder: `build/tools/plugintest` and
  `build/tools/editorshot`. They are now `wahplugintest` and `waheditorshot`, so the old ones
  stay behind, stale. Done in the main checkout and `pedallab-wahlab`; `pedallab-lv2-pedal` keeps
  its own, the baseline's code still using those names. The main checkout's build gets the new
  ones at its next build.
- [ ] **The other worktrees** (`pedallab-treadle` on `feat/phaselab-treadle`, `wahlab-bench` on
  `feat/bench-steady`) meet these when they take main:
  - `core/assets/pedal/` is a package: `pedal.py` is gone, its code is in the modules
  - WahLab's test tools are `wahplugintest` and `waheditorshot`
  - the labs' engines are made with `pedallab_add_engine()`
  - the DSP members with no callers are gone (the list is in the plan's Cleanups)
- [ ] **Test in a host, by hand.** No test reaches these:
  - double-click reset
  - automation
  - the expression pedal's hit areas
  - switching to a model without the extra knob
  - the auto-wah moving the treadle art
  - closing the editor while a file chooser is open

## Decide

- [ ] **PhaseLab in CI's download.** The "Collect" step and the "Check what the binaries need"
  step in `.github/workflows/build.yml` list only WahLab and FuzzLab. It looks like an
  oversight from when PhaseLab was added. Add it, if PhaseLab is to ship.
- [ ] **The three original review files** (`Refactoring Findings - *.md`): keep or delete.
- [ ] **Tick the plan's setup item** "Build main once as the baseline": it was done first.
- [ ] **The sound changes** ("Your call" in the plan). Each would be checked with the bench
  hashes:
  - `WahModel::rangeMin`: −12 on every model, the Range parameter's own minimum, so it never
    clamps. Remove it, or keep it as a hook.
  - FuzzLab's loudness: fuzztool has no `loudness` command. FuzzLab's level trims come from
    220 Hz sines; WahLab and PhaseLab use the BS.1770 riff. Matching them changes FuzzLab's levels.
  - The dummy `lug` nodes in the Phase 45, Phase 90, Small Stone and Tremulator LFOs: each costs
    an unknown in the solver.
  - One Cry Baby core for the GCB95 and the V847: they differ in two values, but their node
    order differs, so the rounding would change.
  - `OpAmp.h`'s π is 7 ULP short; fixing it changes the Tremulator's output.

## Later

- [ ] **DKCircuit's port table** (the plan's 11b), with CompLab's first new device type: one
  table in `prepare()` instead of the `firstXPort` chains, so a new device touches fewer places.
- [ ] **Small runtime points**, when that code is touched anyway:
  - The Learn race: `PedalInput::startLearn` sets `learnReset`, then `learning`. One block can
    count stale changes. One state handshake closes it.
  - The sweep meter: PhaseLab feeds it every oversampled sample, with a `std::log` for the
    Uni-Vibe and the Small Stone. Once per host sample is enough.
  - Text layouts: tooltips are parsed and laid out twice. About, SupportAsk and Tooltips rebuild
    their TextLayouts in every `paint()`.

## Found, not fixed

- [ ] **FuzzLab's switch-plate grip** (a bevel with hardened normals) gets different normals on
  every Blender run, by up to 0.13. Two renders of the same code differ over it, by up to 7/255
  in the preview, so its art never compares exactly.
- [ ] **The greybox preview** gives the materials named `chrome.001` (WahLab's rocker) and
  `rubber.001` (FuzzLab's and PhaseLab's switch plates) the default grey. `greybox_tone` matches
  exact names. This affects the preview only.
- [ ] **The bench report's charts** cut off the left of their axis labels ("10,000" shows as
  "),000").

## Housekeeping

- [ ] **The `pedallab-lv2-pedal` worktree** can go, with its branch `fix/lv2-pedal-setup`
  (merged as fix 7). It held main's baseline build for the checks, and has an uncommitted line in
  `CMakeLists.txt` that builds renderhash.
- [ ] **renderhash**, the scratch host that hashes every sample a built plugin plays, could become
  a core tool for future refactors. Its source is in the session's scratch folder, which a reboot
  may clear: move it first, if it is wanted.
- [ ] **The `pedallab-wahlab` worktree** has an ignored `.tools` link to main's ngspice, for the
  SPICE scripts.
- [ ] **The branch `phaselab-art`** is merged into main and was not part of this work.
