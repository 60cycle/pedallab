# TODO

## Dial in the Boomerang and the Bad Horsie 2 by ear

No measurement of either pedal was found (see "Real pedals measured" in `docs/models.md`), so their
estimated values get dialed in by ear, with the Guts panel in the plugin.

- [x] Guts (Settings, "Guts"): for the current model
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
circuit simulator. Only families where simulating the circuit beats other plugins (captures,
generic DSP): where the sound depends on more than the input at one setting, that is on the
guitar in front (pickup loading, its volume pot), on settings that move while playing
(sweeps, envelopes, LFOs) or on the circuit's own state (bias drift, gating, oscillation).
Order: FuzzLab, then PhaseLab, then CompLab. Overdrives are out (a DriveLab was planned): the Tube Screamer,
Klon, RAT and the like have high-impedance inputs and little that moves, and captures of
real units already do them very well.

- FuzzLab: Fuzz Face Si, Fuzz Face Ge, Rangemaster, Tone Bender MkII, Big Muff, Octavia
- PhaseLab: Phase 90, Small Stone, Uni-Vibe, optical tremolo, Boss TR-2, Tremulus Lune,
  brownface harmonic tremolo (LFO-driven, and the LFO tick and pulse shape are the circuit's)
- WahLab gets the Mu-Tron III (envelope filter), built with PhaseLab: both need the LDR's lag;
  then the EHX Doctor Q and Q-Tron on the same envelope follower
- CompLab: Dyna Comp, Ross, Orange Squeezer, Boss Slow Gear. The sound follows the playing
  and the pickup, and attack and release are the circuit's state: a capture only learns one
  fixed setting. Almost free after PhaseLab: the CA3080 OTA as in the Small Stone, the JFET
  as in the Phase 90.
- Candidates, not planned: ring modulator (Maestro RM-1, MF-102: a diode ring with
  transformers, after the Octavia), analog octave down (Boss OC-2: needs flip-flops)
- Left out: BBD chorus and delay (CE-2, Memory Man), the Fuzz Factory (five knobs: more than
  FuzzLab's parameters and pedal art hold), anything mechanical (spring reverb, tape echo,
  Leslie: a physical model, not a circuit) or digital

Colours: each lab is the same enclosure in its own colour. Only the enclosure changes;
the finish, the dark inset panels, cream lettering, knobs, amber LEDs and wood floor are
shared. No orange or brown (they fight the amber and the wood floor).

- WahLab: black `#1a1a1b` (done)
- FuzzLab: oxblood red `#6b1e1a`
- PhaseLab: deep violet `#3d2a6b`
- Spares for a later lab: navy `#1c3157`, petrol teal `#1d4f55`, silver `#8a8c8e`, cream `#d8cfb8`,
  racing green `#1f4a2e` (lighter than the red so colour-blind users can tell them apart)
- [x] `build_pedal.py` takes the enclosure colour as a parameter, so every lab renders
      from one Blender scene (`core/assets/pedal/pedal.py`), with the shared textures.
- [ ] The lab colour goes in the artwork and the plugin's README header only; the UI
      keeps amber as the shared accent, and the PedalLab logo stays neutral.
- [ ] Before the first render: a swatch strip of every enclosure on the wood floor,
      run through a deuteranopia/protanopia simulation (red and green are the pair at risk).

### 1. Monorepo first, with WahLab as its only plugin

- [x] `git mv` into `core/` and `plugins/wahlab/`. `core/` has only what is clearly shared:
      the solver, the pickup source, the transistor parameters and SPICE models. The rest
      stays with WahLab until FuzzLab needs it.
- [x] One download per platform with every plugin: CI packages `PedalLab-<platform>.zip`,
      one version for all (`project(PedalLab VERSION ...)`).
- [x] Rename the repo to pedallab (GitHub redirects the old URLs).

### 2. FuzzLab: silicon Fuzz Face (no simulator changes: two BC109C NPNs)

- [x] SPICE netlist (`plugins/fuzzlab/reference/spice/fuzzface_si.lib`, after Fuzz Central's
      schematic) and transient references: a sine at 3 mV..1 V, Fuzz 0/0.5/1, line source
      and a single coil with the guitar volume at 10 and 5.
- [x] Time-domain comparison (`plugins/fuzzlab/reference/compare.py`: waveform and H1..H5
      against SPICE): within 1.6 % RMS, harmonics within 0.1 dB. Its own script for now;
      WahLab's `compare.py` and it could share a module when PhaseLab adds a third.
- [x] A model interface for fuzzes (`FuzzModel`: knobs by role, pot and taper, level trim)
      and the engine (`Fuzz`), with the guitar's volume pot in the source (`core/dsp/Source.h`).
- [x] C++ model on `DKCircuit`, validated. Level trim: 0 (the only model so far).
- [x] CLI tool: `fuzztool render`, a DI recording through the model at 4x. The guitar
      volume cleans it up (10 mV in at volume 1/4: no distortion; with a buffer in front, none).
      Transistor gain: kept at the BC109C's (hFE 677), which biases Q2 at 3.4 V. Selected
      low-gain pairs (70/120, Fuzz Central's figures) saturate Q2 with the stock resistors.
- [ ] Listen to the renders at several settings, against recordings of a real silicon Face.
- [ ] Oversampling for clipping: the plugin runs it at 4x (88.2..192 kHz, Quality); listen for
      aliasing at Normal against High.
- [x] `plugins/fuzzlab/` (second `juce_add_plugin`): plain editor (Model, Volume, Fuzz, Tone,
      Guitar volume, Source, Drive, Output, Quality, Fuzz on), `fuzzplugintest`. In CI: built
      and tested.
- [x] The pedal art, the editor on it (a model's third knob, the Big Muff's Tone, is on the
      display), and FuzzLab in the release zip.
- [x] The core's namespace is `pedal::` now; the wah code reaches it through
      `using namespace pedal` in `WahModel.h`. Shared: `Pot.h`, the guitar (`addGuitar`),
      `DryDelay.h` (`core/plugin/`). Still per plugin: the JUCE settings in each
      `CMakeLists.txt` and the Source parameter's choices.

### 3. The rest of FuzzLab: germanium first, checked against real pedals

Germanium is where the simulation can beat every other plugin and where it can be most wrong:
the sound hangs on the transistors (gain, leakage, bias), and real units vary a lot. Matching
SPICE proves the solver, not the model; the wahs only got right once fitted to measured pedals.

- [x] Germanium transistors: PNP (positive ground), leakage and charge storage (the audio
      types are slow, fT about 1 MHz). The OC44 is a measured card (Holmes et al.), the
      NKT275 has the gain and leakage of a pair selected the way R.G. Keen describes, the OC75
      is fitted to an original Tone Bender's voltages (`core/spice/transistors.lib`).
- [ ] Guts (gear menu) per model: transistor gain, leakage and fT, and the select-on-test
      resistors, with the bias they give. Dial each germanium model in by ear against
      recordings of real units.
- [ ] A real-pedal reference for every model: re-amped recordings or published captures of a
      known unit at known settings (Source on line, to match the re-amp box), compared like the
      SPICE transients. The Rangemaster's response has the shape of Keen's measured original but
      about 3x its gain (his test conditions are unknown).
- [ ] Bias drift: played hard, the coupling caps shift the bias (the sputter, the gated decay);
      check it against a real germanium Face.
- [x] Models: Ge Fuzz Face, Rangemaster, Tone Bender MkII.
- [x] Two-terminal diodes (diodes in feedback loops), then the Big Muff.
- [x] Octavia last: an ideal transformer in `DKCircuit` (`addTransformer`), at the inductance
      builders measured on the Xicon 42TM022 the reissue uses (the original's is unknown).
- [ ] The overall output level: every model is trimmed to the Si Face's loudness, which sits at
      about -24 dBFS with the knobs at their start. Pick the reference level.

### 4. Mu-Tron III and PhaseLab

- [ ] LDR lag (fast to light, slow to dark; for the Uni-Vibe also the lamp's thermal lag): one
      model for the Mu-Tron III, the Uni-Vibe and the optical tremolo.
- [ ] Mu-Tron III in WahLab: an envelope follower drives the LED, its LDRs tune a
      state-variable filter.
- [ ] JFETs (Phase 90) and OTAs (Small Stone), then PhaseLab.
- [ ] Tremolos: TR-2, Tremulus Lune, brownface harmonic tremolo.
- [ ] Doctor Q and Q-Tron in WahLab, on the Mu-Tron's envelope follower.

### 5. CompLab

- [ ] Dyna Comp and Ross (CA3080), Orange Squeezer (JFET), Slow Gear (envelope-driven swell).
- [ ] References that move: plucked notes at several levels, compared over time (attack,
      release, pumping), not one sine level per setting.

### Later

- [ ] Pedals in a chain, in one simulation: wah into Fuzz Face is the classic bad pairing (the
      fuzz loads the wah), which no two separate plugins can reproduce.
