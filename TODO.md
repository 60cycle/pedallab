# TODO

## Dial in the Boomerang and the Bad Horsie 2 by ear

No measurement of either pedal was found (see "Real pedals measured" in `docs/models.md`), so their
estimated values get dialed in by ear, with a dev panel in the plugin.

- [x] Dev panel (Settings, "Dev panel"): for the current model
      - pedal travel, live: taper base, heel and toe rotation (every model)
      - part values, the circuit rebuilt when the slider stops (a small click):
        Boomerang L1 loss and R2 (4.7k on Maestro's schematic, 1.5k and 1k reported),
        Bad Horsie 2 L1 loss and LDR2's range (assumed 1k..1M)
      - heel / mid / toe peak and Q of the current values, measured in the background
      - Reset (model values), Copy (the values as text, to paste back)
      - saved with the project; no extra CPU while playing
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

## More wah models (later, after the GCB-95 is done)

Circuits are collected in `plugins/wahlab/reference/collected/` (see its README for the list).

Steps per model: "Adding a wah model" in `docs/development.md`.

- [x] Guitarix circuits (V847, Colorsound, Maestro Boomerang): SPICE subcircuits, reference sweeps, C++ models, validated
      (`compare.py`), model menu in the editor.
- [x] Checked against published measurements where any exist: GCB-95 (CCRMA), V847 and
      Colorsound (Helmholtz, `plugins/wahlab/reference/measured.py`). Open: real transistor models instead
      of guitarix's Ebers-Moll values for the BC109C and BC368 (only the MPSA18 has a
      vendor card); neither changes the sweep much (Colorsound toe: none, heel 4 % over
      hFE 250..1200).
- [x] Inductor losses and pedal taper for the GCB-95, fitted to published measurements
      (`plugins/wahlab/reference/fit_gcb95.py`); the other models since (next item). Level-dependent core loss
      was tried and dropped (see "Open points" in `docs/models.md`).
- [x] GCB-95 netlist cross-checked against LiveSPICE, camilotejeiro and guitarix
      (see "GCB-95 findings" in `docs/models.md`): no differences in the wah core. The supply is 9 V (zener
      across it, no series diode), not guitarix's 8.15 V.
- [x] V847 and Colorsound fixed to measurements of real pedals (`plugins/wahlab/reference/measured.py`).
      Boomerang and Bad Horsie 2: typical core loss added (estimate); no measurement found
      of either, nor of the Bad Horsie's LDR range. Oscillation limits re-mapped
      (`wahtool stability`): the Colorsound no longer needs one, the Boomerang's is wider.
- [ ] Remaining collected files (Vox V847 KiCad, z2amiller WahWahWah voicings,
      jorgelandiars) as cross-checks or new models.
- [ ] Write netlists by hand for wahs with no file yet: Vox Clyde McCoy (660 mH),
      Thomas Organ Cry Baby, Dunlop 535Q, Fulltone Clyde, using the leads in
      `plugins/wahlab/reference/collected/README.md`.
- [ ] Morley Bad Horsie 2: SPICE reference and C++ model done and validated (from
      Morley's Rev A print, transcribed twice independently and matched). Open:
      - LDR2's resistance range is assumed (1k..1M), and its law over the pedal
        travel: measure a real pedal, or find a published sweep range.
      - Rev B (said to differ in part values only) not found yet.
      - Contour mode: done as `badhorsie2contour`, with the CONTOUR knob as the model's
        extra knob. WAH LEVEL is fixed (use OUTPUT LEVEL). Which way Morley's knobs
        turn is not on the print: clockwise = higher Contour peak is a guess.
      - CPU: 10 % of one core at 96 kHz (GCB-95: 3 %). The four op-amps' clamps are
        half the Newton ports; a cheaper clamp or skipping them below the clip level
        would help.
- [ ] Check licenses before publishing: several collected files state none.

## PedalLab: more pedal plugins, one repo, one download

Plan: one plugin per pedal family, each with several models like WahLab, all from the same
circuit simulator. Order: FuzzLab, DriveLab, PhaseLab.

- FuzzLab: Fuzz Face Si, Fuzz Face Ge, Tone Bender MkII, Big Muff, Fuzz Factory, Octavia
- DriveLab: Rangemaster, Tube Screamer, Klon, Bluesbreaker, Distortion+, RAT
- PhaseLab: Phase 90, Uni-Vibe, Small Stone, optical tremolo
- WahLab gets the Mu-Tron III (envelope filter)
- Left out: compressors (Dyna Comp, Ross), BBD chorus and delay (CE-2, Memory Man)

### 1. Monorepo first, with WahLab as its only plugin

- [x] `git mv` into `core/` and `plugins/wahlab/`. `core/` has only what is clearly shared:
      the solver, the pickup source, the transistor parameters and SPICE models. The rest
      stays with WahLab until FuzzLab needs it.
- [x] One download per platform with every plugin: CI packages `PedalLab-<platform>.zip`,
      one version for all (`project(PedalLab VERSION ...)`).
- [ ] Rename the repo to pedallab (GitHub redirects the old URLs). Check the name is free first.

### 2. FuzzLab: silicon Fuzz Face (no simulator changes: two BC109C NPNs)

- [ ] SPICE netlist (`plugins/fuzzlab/reference/spice/`) and transient references: a sine
      at several input levels, Fuzz and Volume positions, guitar volume at 10 and 5 (pickup via `Source`).
- [ ] Time-domain comparison tool (waveform and harmonics against the SPICE transients):
      WahLab's `compare.py` already does this for the wahs (sine in, rms error, H1..H5);
      move it to `core/` and make it pedal-agnostic. Every fuzz and drive model reuses it.
- [ ] A model interface for non-wah pedals (knob list, level trim) next to `WahModel`.
- [ ] C++ model on `DKCircuit`, validated, level-matched.
- [ ] CLI tool: a DI recording through the model to a WAV, at a few settings. Checkpoint:
      does it clean up with the guitar volume like the real pedal?
- [ ] Oversampling for clipping: check how ≥ 88.2 kHz sounds, expect 4× or more.
- [ ] `plugins/fuzzlab/` (second `juce_add_plugin`): greybox art, Fuzz, Volume, SOURCE.
      In CI: build it, its plugintest, and collect it into the same zip.
- [ ] The core's namespace is still `wah::`: rename it (`pedal::`) once FuzzLab uses it.
      Shared plugin code (JUCE settings in `plugins/wahlab/CMakeLists.txt`, pickup source
      parameter) moves to `core/` then too.

### 3. Then

- [ ] Germanium Fuzz Face: PNP (positive ground) and germanium parameters (leakage).
- [ ] Two-terminal diodes (diodes in feedback loops: Big Muff, Tube Screamer).
- [ ] The rest of FuzzLab, then DriveLab (op-amp macro model with gain-bandwidth for the RAT),
      then PhaseLab (JFETs, LDR lag, OTAs).
