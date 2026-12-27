# TODO

## Before the first release

What the release needs, besides the comparisons with real pedals (each lab's section below).

### Must be done

- [ ] **The release pipeline: its first run.** `/release` (`tools/release.py`,
      `.github/workflows/release.yml`) is untried. `build.yml`, which it calls, passes on every
      platform, installers and auval included (fa3fe64). Release after the hand tests below.
- [ ] **Test in a host, by hand**, the release build (`-DPEDALLAB_DEV=OFF`) as well as Dev. No
      test reaches these:
      - the installers, on a real Windows PC and Mac: the warning and its way past (as the
        README says), every lab and only some, a second install over the first, the DAW
        finding each plugin; on Windows the uninstall, on macOS the plugins loading with no
        `xattr`
      - double-click reset
      - automation
      - the expression pedal's hit areas
      - switching to a model without the extra knob
      - the auto-wah moving the treadle art
      - closing the editor while a file chooser is open
      - the first-open pedal question, and the pedal setup kept per project
      - matching DRIVE, from the gear and from IN (lit under the mouse): the pickups picked in
        it (hover, tooltips, the pedal's switch following), a pause, a clip, Undo, a new instance
        starting matched (an LV2 host showing it too), SOURCE moving DRIVE
      - the update tag in the top bar, and About's links
      - the JPEG XL art moving (quality 70, chosen on stills): no flicker in the knob and speed
        pedal sweeps, no seam where a patch meets the background, the speed pedal smooth

### Worth doing

- [ ] **The download's size.** The art is built into every binary, now as JPEG XL (a third of
      the JPEG it was): on Linux PhaseLab's VST3 is 29 MB, WahLab's 24 and FuzzLab's 22. The
      macOS zip has each lab as a universal VST3 and AU, so the art four times over: art loaded
      from the bundle's `Contents/Resources` instead would be in each bundle once. CI's first
      universal build with libjxl (fa3fe64) makes a 183 MB `.pkg`. The speed pedal's shadow
      (PhaseLab, below) is still 9 of PhaseLab's 12 MB of art.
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
- [ ] Two of the best-known fuzzes are missing: Buzz 62 ([Maestro Fuzz-Tone]) and Scoop 68
      ([Univox Super-Fuzz]). The engine has every part. The MODEL knob's six positions are all
      taken, so the pedal needs a new render, with eight.

[Maestro Fuzz-Tone]: https://grwhitehead.github.io/us3213181
[Univox Super-Fuzz]: https://vero-p2p.blogspot.com/2020/07/univox-super-fuzz-vero-layout.html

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
- [ ] The speed pedal's release art is 9 of the art's 12 MB (WahLab's whole art: 7 MB): its 64
      frames are 1494 x 2528 px, because the patch reaches 42 mm past the treadle on every side
      for its shadow (`Expression.SHADOW_MM`). About 20 mm would roughly halve it; check that
      the shadow is not cut off at the toe-down and heel-down frames, then render release
      again (about 50 minutes).
- Left out: Boss TR-2 (its VCA chip is a black box), Mu-Tron Bi-Phase (too many controls).
  Later, maybe: Maestro PS-1 (six JFET stages).

## CompLab

- [ ] Check each model against recordings of a real unit: none found yet. Most in doubt: the
      Squeezer's threshold (its JFETs are fitted to one unit's DC voltages, whose gate reading does
      not fit), and the Diamond's release (its vactrol's cell is fitted to the data sheet's
      typical curves).
- Left out: the Demeter Compulator: one schematic found, nothing to check it against.

## SpringLab

- [ ] Measure a long pan (an Accutronics type 4): the 2 LONG and 3 LONG are the maker's delays
      with one measured spring's treble. And how much a pan returns: set from one test point of
      Fender's reissue (6 mV for 50 mV in).
- [ ] Check each model against recordings of a real unit: none found yet.
- [ ] The driver transformers are their Hammond replacements' data (1750AX, 1750A) with turns
      ratios from one measurement each: measure an original's leakage and primary inductance.
- [ ] A solid-state unit. Tried: the Surfy Industries SurfyBear (JFETs, a MOSFET current source
      into the pan). Its circuit matches the maker's check voltages and SPICE at DC, but the
      solver does not follow the current source when the coil's kick drives its output above the
      supply: Newton cycles and falls back thousands of times a second. It needs a solver that
      follows that fold, or a smoother MOSFET (body diode, subthreshold), at a CPU cost worth it.
      Without MOSFETs: General Guitar Gadgets' Stage Center Reverb (op-amps).
- More that fit: Hoffman's ReVibe, the Fisher K-10 Space Expander, the Premier 90, Fender's
  FR-1000, the Grampian 636.

## Every lab

Built once in `core/plugin`, so every lab gets it.

- [ ] Small runtime points, when that code is touched anyway:
      - The Learn race: `PedalInput::startLearn` sets `learnReset`, then `learning`, so one
        block can count stale changes. One state handshake closes it.
      - The sweep meter: PhaseLab feeds it every oversampled sample, with a `std::log` for the
        Uni-Vibe and the Small Stone. Once per host sample is enough.
      - Text layouts: tooltips are parsed and laid out twice; About, SupportAsk and Tooltips
        rebuild their TextLayouts in every `paint()`.
- [ ] The DRIVE match's pickup levels (`core/plugin/DriveMatch.cpp`): the loudest playing hits
      the circuit at 0.45 V as a single coil, 0.63 V buffered, 0.85 V as a humbucker, as
      published (Elliott Sound Products, 2021: chords peaking at 0.45 V on single coils, 0.85 V
      on a humbucker, light strings; hard playing about 6 dB more), but guitars differ
      more than single coils from humbuckers. Check them against a real guitar measured at the
      jack, played hard.

## Next labs

Seven more labs make a board of twelve. They are in building order, with the best-known pedals of
each kind that the engine can do: nothing digital, no black-box chips, no more knobs than the panel
holds. A model is named for its sound and its year. A link is the schematic found; the pedals
without one still need it. The pictures are drafts. First, the download's size (above): every lab
adds to it.

<p>
  <img src="docs/images/next-labs/echolab.svg" width="24%" alt="EchoLab: a silver echo pedal">
  <img src="docs/images/next-labs/choruslab.svg" width="24%" alt="ChorusLab: a light blue chorus pedal">
  <img src="docs/images/next-labs/flangelab.svg" width="24%" alt="FlangeLab: a magenta flanger pedal">
  <img src="docs/images/next-labs/autowahlab.svg" width="24%" alt="AutoWahLab: a mint green auto-wah pedal">
  <img src="docs/images/next-labs/tremlab.svg" width="24%" alt="TremLab: a cream tremolo pedal">
  <img src="docs/images/next-labs/octavelab.svg" width="24%" alt="OctaveLab: a blue octave pedal">
  <img src="docs/images/next-labs/drivelab.svg" width="24%" alt="DriveLab: a dark green overdrive pedal">
</p>

- [ ] **EchoLab**, analog echo: Dark 81 ([Boss DM-2]), Warble 78 ([Electro-Harmonix Deluxe Memory
      Man]) and, later, Tape 70 ([Maestro Echoplex EP-3]). New in the engine: the bucket-brigade
      chip and its compander, and for Tape 70 a physical model of the tape, as SpringLab has of
      its springs. Check the name in the trademark registers before its first release: a new name
      later breaks LV2 projects.
- [ ] **ChorusLab**, chorus and vibrato: Warm 79 ([Boss CE-2]), Deep 79 ([Electro-Harmonix Small
      Clone]), Lush 76 (Boss CE-1) and Vibrato 82 (Boss VB-2). Nothing new in the engine after
      EchoLab. The TC Electronic Stereo Chorus of 1976 belongs here too, once its schematic is
      found.
- [ ] **FlangeLab**, flanger: Jet 76 ([MXR Flanger]), Metallic 80 ([Boss BF-2]), Liquid 76
      ([Electro-Harmonix Electric Mistress]) and Wide 77 ([A/DA Flanger]). Nothing new in the
      engine after EchoLab. The MXR, Mistress and A/DA schematics are for a newer delay chip, and
      the Mistress is a later version: the original values need a second source.
- [ ] **AutoWahLab**, a wah that the picking plays: Funk 72 ([Mu-Tron III]), Quack 76
      ([Electro-Harmonix Doctor Q]) and Squelch 82 ([DOD FX25]). Nothing new in the engine.
- [ ] **TremLab**, the three tremolos of Fender's amps: Optical 63 (blackface), Harmonic 60
      (brownface) and Bias 64 (the Princeton Reverb, whose schematic SpringLab's Black 64 already
      uses). New in the engine: a neon lamp for Optical 63, and a 6V6 output stage for Bias 64.
      The Tremulator stays in PhaseLab, where saved projects look for it.
- [ ] **OctaveLab**, octaves down and up: Sub 82 (Boss OC-2), Rumble 74 ([MXR Blue Box]) and Up 73
      ([Dan Armstrong Green Ringer]). New in the engine: flip-flops, which halve the pitch.
- [ ] **DriveLab**, overdrive and distortion: Mids 79 ([Ibanez TS808]), Blues 91 ([Marshall
      Bluesbreaker]), Clear 94 ([Klon Centaur]), Crunch 74 ([MXR Distortion+]), Bite 78
      ([Boss DS-1]) and Growl 79 ([ProCo RAT]). New in the engine: an op-amp with a slew limit,
      for Growl 79. Last, because captures already do these well.
- [ ] With the next new device type, give DKCircuit a port table: one table in
      `prepare()` instead of the `firstXPort` chains, so a new device touches fewer places.
- [ ] Pedals in a chain in one simulation (wah into Fuzz Face).

[Boss DM-2]: https://aionfx.com/project/amethyst-analog-delay/
[Electro-Harmonix Deluxe Memory Man]: https://www.madbeanpedals.com/projects/_folders/Delay/pdf/Skoolie24.pdf
[Maestro Echoplex EP-3]: https://music-electronics-forum.com/filedata/fetch?id=870659
[Boss CE-2]: https://aionfx.com/project/azure-analog-chorus/
[Electro-Harmonix Small Clone]: https://aionfx.com/project/lithium-analog-chorus/
[MXR Flanger]: https://www.madbeanpedals.com/projects/_folders/FilterMod/pdf/Collosalus24.pdf
[Boss BF-2]: https://aionfx.com/project/aerolith-analog-flanger/
[Electro-Harmonix Electric Mistress]: https://www.madbeanpedals.com/projects/_folders/FilterMod/pdf/CurrentLover24.pdf
[A/DA Flanger]: https://moosapotamus.net/wp-content/uploads/2024/01/ADA-MN3007-rev5-Jan2010-Documentation-rev20120225.pdf
[Mu-Tron III]: https://aionfx.com/project/lumitron-resonant-filter/
[Electro-Harmonix Doctor Q]: https://www.muzique.com/schem/doctor-q.gif
[DOD FX25]: https://www.madbeanpedals.com/projects/_folders/FilterMod/pdf/Flunkee.pdf
[MXR Blue Box]: https://pedalparts.co.uk/docs/BlueFool.pdf
[Dan Armstrong Green Ringer]: https://generalguitargadgets.com/effects-projects/octave/dan-armstrong-green-ringer/
[Ibanez TS808]: https://www.electrosmash.com/posts/tube-screamer-analysis/
[Marshall Bluesbreaker]: https://github.com/dsharlet/LiveSPICE/blob/master/Tests/Examples/Marshall%20Blues%20Breaker.schx
[Klon Centaur]: https://www.electrosmash.com/posts/klon-centaur-analysis/
[MXR Distortion+]: https://www.electrosmash.com/posts/mxr-distortion-plus-analysis/
[Boss DS-1]: https://www.electrosmash.com/posts/boss-ds1-distortion-analysis/
[ProCo RAT]: https://github.com/dsharlet/LiveSPICE/blob/master/Tests/Examples/Pro%20Co%20Rat.schx

## Tools

- [ ] FuzzLab's switch-plate grip (a bevel with hardened normals) gets different normals on
      every Blender run, by up to 0.13: two renders of the same code differ over it, by up to
      7/255 in the preview, so its art never compares exactly.
- [ ] The greybox preview gives the materials `chrome.001` (WahLab's rocker) and `rubber.001`
      (FuzzLab's and PhaseLab's switch plates) the default grey: `greybox_tone` matches exact
      names. Preview only.
- [ ] The bench report's charts cut off the left of their axis labels ("10,000" shows as
      "),000").
