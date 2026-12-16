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
- [ ] The GUITAR knob looks like a Fender volume knob (the guitar's own knob, not a pedal's).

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
- [ ] The speed pedal's release art is 29 of the art's 37 MB (WahLab's whole art: 25 MB): its 64
      frames are 1494 x 2528 px, because the patch reaches 42 mm past the treadle on every side
      for its shadow (`Expression.SHADOW_MM`). About 20 mm would roughly halve it; check that
      the shadow is not cut off at the toe-down and heel-down frames, then render release
      again (about 50 minutes).
- Left out: Boss TR-2 (its VCA chip is a black box), brownface harmonic tremolo (tubes),
  Mu-Tron Bi-Phase (too many controls). Later, maybe: Maestro PS-1 (six JFET stages).

## Every lab

Built once in `core/plugin`, so every lab gets them.

- [ ] Expression pedal in FuzzLab, as WahLab and PhaseLab (the speed) have: the GUITAR knob for
      volume swells. It is in core (PedalSetup.h); a ModelLab lab names the knob the pedal is,
      and its art can stand one beside the pedal (`core/assets/pedal/expression.py`). The foot
      controller is set up in Settings (the gear icon) as in the other labs, mapped to GUITAR.
- [ ] DRIVE auto-calibration: play for a few seconds and the plugin sets DRIVE so the playing
      hits the circuit at a real pickup's level (full scale about 1 V). Today the level is a
      guess, and the circuits react strongly to it.

## Next labs

- [ ] CompLab.
- [ ] Pedals in a chain in one simulation (wah into Fuzz Face).
