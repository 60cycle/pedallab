# TODO

## Before the first release

What the release needs, besides the comparisons with real pedals (each lab's section below).

### Must be done

- [ ] **The release pipeline.** CI's "Collect" and "Check what the binaries need" steps and its
      auval list only WahLab and FuzzLab: PhaseLab is missing from the download. GitHub Actions
      last ran on 2026-12-14, and its last three runs on main never started: GitHub refused the
      jobs over the account's billing (a failed payment or the spending limit). Its packaging
      would have failed too, on the signature font's licence, which `collect-licenses.sh` no
      longer asks for. The first run since builds libjxl (the art is JPEG XL) on every platform.
- [ ] **Make the repo public.** The update check (`core/plugin/UpdateCheck.cpp`), About's links
      (the website, Report a bug) and the README's Download all point at
      `github.com/60cycle/pedallab`, which is private: for anyone else they are not found, and the
      update check fails without a word. The history can be shown: the collected circuits with no
      stated license were never committed. First take the refactoring notes off the root: what is
      still open in `Refactoring Leftovers.md` goes here or to the Issues, then the three
      `Refactoring *.md` go.
- [ ] **Test in a host, by hand**, the release build (`-DPEDALLAB_DEV=OFF`) as well as Dev. No
      test reaches these:
      - double-click reset
      - automation
      - the expression pedal's hit areas
      - switching to a model without the extra knob
      - the auto-wah moving the treadle art
      - closing the editor while a file chooser is open
      - the first-open pedal question, and the pedal setup kept per project
      - the update tag in the top bar, and About's links
      - the JPEG XL art moving (quality 70, chosen on stills): no flicker in the knob and speed
        pedal sweeps, no seam where a patch meets the background, the speed pedal smooth

### Decide now

A change to the sound or to what a project saves is free until the release; after it, it
changes every project already saved.

- [ ] **FuzzLab's output level.** Every model is trimmed to the Si Face's loudness, about
      -24 dBFS with the knobs at their start: pick the reference level. And how it is measured:
      FuzzLab's trims come from 220 Hz sines, WahLab's and PhaseLab's from the BS.1770 riff
      (fuzztool has no `loudness` command). Matching them changes FuzzLab's levels.
- [ ] **The small sound changes** left from the refactoring ("Your call" in
      `Refactoring Findings.md`), each checked with the bench hashes:
      - `WahModel::rangeMin`: -12 on every model, the Range parameter's own minimum, so it never
        clamps. Remove it, or keep it as a hook.
      - The dummy `lug` nodes in the Phase 45, Phase 90, Small Stone and Tremulator LFOs: each
        costs an unknown in the solver.
      - One Cry Baby core for the GCB95 and the V847: they differ in two values, but their node
        order differs, so the rounding would change.
      - `OpAmp.h`'s π is 7 ULP short; fixing it changes the Tremulator's output.
- [ ] **The faster Uni-Vibe and Small Stone** (PhaseLab, below): it changes the output at the
      solver's tolerance, so before the release or not at all.
- [ ] **What is fixed for good** once released, checked once more: the plugin codes, the
      manufacturer code `Crwh` (from when WahLab was alone), the LV2 URIs
      (`urn:60cycle:<Lab>`), the parameter IDs, the Guts part keys (`PartSpec::key`) and the
      preset format. And the version: `CMakeLists.txt` says 0.1.0, which the update check
      compares with the release's tag.

### Worth doing

- [ ] **The download's size.** The art is built into every binary, now as JPEG XL (a third of
      the JPEG it was): on Linux PhaseLab's VST3 is 29 MB, WahLab's 24 and FuzzLab's 22. The
      macOS zip has each lab as a universal VST3 and AU, so the art four times over: art loaded
      from the bundle's `Contents/Resources` instead would be in each bundle once. No universal
      binary has been built with libjxl yet: check CI's first macOS build. The speed pedal's
      shadow (PhaseLab, below) is still 9 of PhaseLab's 12 MB of art.
- [ ] **FuzzLab's aliasing.** The clipping runs at 4x (88.2..192 kHz, Quality); listen for
      aliasing at Normal against High.

## WahLab

### Dial in the Boomerang and the Bad Horsie 2 by ear

No measurement of either pedal was found (see "Real pedals measured" in `docs/models.md`), so their
estimated values get dialed in by ear, with the Guts panel in the plugin (Settings, "Guts").

- [ ] Dial-in process, per model:
      1. Reference: recordings of the real pedal (demos, isolated tracks), heel and toe
         held where possible; note what they show (heel/toe pitch, how sharp the heel is).
      2. Travel first: heel and toe rotation until the sweep's ends sit where the reference's
         do (the readout gives the peaks), then the taper for how the sweep moves between.
      3. Then the resonance: L1 loss for how sharp and loud the heel is (more loss = lower
         Q); for the Boomerang, R2 for the gain and how vocal the peak is.
      4. Check with a guitar at several Drive settings and both footswitches; watch that
         the Boomerang stays clear of oscillating (`wahtool stability`).
      5. Copy the values, put them in `plugins/wahlab/dsp/models/*.cpp` and the SPICE netlist, regenerate
         the sweep (`run_sweep.py`), peakHz, `compare.py`, and note in `docs/models.md` that the
         values were dialed in by ear (and against which reference).

### Models

No new wah models for now: the open work is on the ones WahLab has. Circuits are collected in
`plugins/wahlab/reference/collected/` (see its README for the list).

- [ ] Real transistor models instead of guitarix's Ebers-Moll values for the BC109C and BC368
      (only the MPSA18 has a vendor card); neither changes the sweep much (Colorsound toe:
      none, heel 4 % over hFE 250..1200).
- [ ] Morley Bad Horsie 2:
      - LDR2's resistance range is assumed (1k..1M), and its law over the pedal
        travel: measure a real pedal, or find a published sweep range.
      - Rev B (said to differ in part values only) not found yet.
      - Which way Morley's knobs turn is not on the print: clockwise = higher Contour
        peak is a guess.

## FuzzLab

Germanium is where the simulation can beat every other plugin and where it can be most wrong:
the sound hangs on the transistors (gain, leakage, bias), and real units vary a lot. Matching
SPICE proves the solver, not the model; the wahs only got right once fitted to measured pedals.

- [ ] Dial each model in by ear with the Guts panel (transistor gain, leakage and fT, the
      select-on-test resistors and the bias they give), against recordings of real units;
      germanium first.
- [ ] A real-pedal reference for every model: re-amped recordings or published captures of a
      known unit at known settings (Source on line, to match the re-amp box), compared like the
      SPICE transients. The Rangemaster's response has the shape of Keen's measured original but
      about 3x its gain (his test conditions are unknown).
- [ ] Bias drift: played hard, the coupling caps shift the bias (the sputter, the gated decay);
      check it against a real germanium Face.

## PhaseLab

Phasers and an optical tremolo, picked where the circuit is the sound: parts that move with the
playing (the JFETs), the circuit's own LFO shape, controls that pull on each other (the
Uni-Vibe's Speed and Intensity) and the lag of a lamp or LED and its LDRs.

All five models are validated against SPICE (docs/models.md); what is open is a real unit.

- [ ] Check each model against recordings of a real unit (none found yet for the Small Stone
      and the Tremulator):
      - Phase 90: the sweep's range (the JFETs are the data sheet's middle, the trimmer set by
        hand) and the LFO's shape, which rises over 52-60 % of its cycle where Eichas et al.
        (DAFx-14) measured the falling edge as the longer one.
      - Phase 45: the sweep's range, as for the Phase 90.
      - Uni-Vibe: other units' LDRs and lamps.
      - Small Stone: RATE's taper (the parts list says log, not which way round); Issues other
        than J, their values and parts not yet compared.
      - Tremulator: the trimmer's factory setting (the model takes its middle); the cell's
        traps (a cell lit from the dark starts slower than the model's), if a real unit's
        sound asks for them.
- [ ] Uni-Vibe and Small Stone: 30 % and 28 % of a core at 96 kHz, the labs' costliest, and at
      192 kHz their slowest blocks near the budget (hard picking, and the Small Stone's LFO
      flipping fast). What is left: fewer Newton iterations on hard transients (a better
      predictor, or the step's factors reused across samples), which changes the output at
      the solver's tolerance and needs the bench to count full and reused steps apart.
- [ ] The speed pedal's release art is 9 of the art's 12 MB (WahLab's whole art: 7 MB): its 64
      frames are 1494 x 2528 px, because the patch reaches 42 mm past the treadle on every side
      for its shadow (`Expression.SHADOW_MM`). About 20 mm would roughly halve it; check that
      the shadow is not cut off at the toe-down and heel-down frames, then render release
      again (about 50 minutes).
- Left out: Boss TR-2 (its VCA chip is a black box), brownface harmonic tremolo (tubes),
  Mu-Tron Bi-Phase (too many controls). Later, maybe: Maestro PS-1 (six JFET stages).

## Every lab

Built once in `core/plugin`, so every lab gets it.

- [ ] DRIVE auto-calibration: play for a few seconds and the plugin sets DRIVE so the playing
      hits the circuit at a real pickup's level (full scale about 1 V). Today the level is a
      guess, and the circuits react strongly to it.

## Next labs

- [ ] CompLab.
- [ ] Pedals in a chain in one simulation (wah into Fuzz Face).
