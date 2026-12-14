# TODO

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
      - CPU: 10 % of one core at 96 kHz (GCB-95: 3 %). The four op-amps' clamps are
        half the Newton ports; a cheaper clamp or skipping them below the clip level
        would help.
- [ ] Check licenses before publishing: several collected files state none.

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
- [ ] Oversampling for clipping: the plugin runs it at 4x (88.2..192 kHz, Quality); listen for
      aliasing at Normal against High.
- [ ] The overall output level: every model is trimmed to the Si Face's loudness, which sits at
      about -24 dBFS with the knobs at their start. Pick the reference level.

## Next labs

- [ ] PhaseLab, then CompLab.
- [ ] Pedals in a chain in one simulation (wah into Fuzz Face).
