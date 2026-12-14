# How the models were made

The research behind each of WahLab's wah models, and FuzzLab's fuzzes and PhaseLab's phasers at the end: where each circuit comes from, what was
changed to match real pedals, and what is still an estimate. The [README](../plugins/wahlab/README.md#how-the-models-were-made)
has the short version; [development.md](development.md) has the tools these numbers come from.

Product names are trademarks of their respective owners, who are not associated or
affiliated with WahLab and do not endorse it. They are used only to identify the
pedals whose circuits were studied.

## The models

Sweep = the peak at heel and toe with the pedal mapping in the model's file;
Q and gain = at the pot's ends (line source, `plugins/wahlab/reference/out/<id>/metrics.csv`).

| id | Menu name | Based on | Source | Sweep | Q toe..heel | Peak gain | Transistors |
|---|---|---|---|---|---|---|---|
| `gcb95` | Classic 95 | Dunlop GCB-95 | Cushychicken LTspice, fitted to CCRMA's measurement | 470 Hz - 2.16 kHz | 2.7 - 8.1 | +16..19 dB | MPSA18 |
| `v847` | Brit 67 | Vox V847 | guitarix, fixed to a measured V847 | 488 Hz - 2.2 kHz | 2.7 - 8.0 | +15..17 dB | MPSA18 |
| `colorsound` | Color 70 | Colorsound | guitarix, fixed to measured Sola Sound wahs | 323 Hz - 2.08 kHz | 4.0 - 14 | +21..24 dB | BC109C |
| `boomerang` | Boomer | Maestro Boomerang | guitarix, estimated inductor losses | 408 Hz - 1.34 kHz | 3.6 - 18 | +23..35 dB | BC368 |
| `badhorsie2` | Wild Horso | Morley Bad Horsie 2 | Morley print, transcribed | 372 Hz - 1.85 kHz | 2.5 - 4.5 | +12..18 dB | 2N3904, TL074 |
| `badhorsie2contour` | Wild Horso Contour | Morley Bad Horsie 2, Contour mode | Morley print, transcribed | the same, plus a fixed peak at 470 Hz - 3.3 kHz (CONTOUR) | 0.7 - 5.0 | +11..22 dB | 2N3904, TL074 |

The guitarix circuits (`plugins/wahlab/reference/collected/guitarix-gschem/*.sch`) were netlisted
from the gschem files with the stock gEDA symbols, keeping every part and designator,
including the inductor DC resistance drawn on each. Caveats:

- guitarix gives the transistors only Is, Bf and Br (Ebers-Moll, no Early effect).
- The V847 and the Colorsound are fixed to measurements of real pedals (see "Real pedals
  measured" below): the V847 has a plain 100k pot (guitarix adds 10k at each end) and
  the inductor's losses, 100 ohm; the Colorsound loses R10 (1k from the pot to ground)
  and has 70 ohm of inductor losses. Their pedal travel is fitted to the measured heel
  and toe peaks, with the GCB-95's fitted taper (V847) and guitarix's a=5 (Colorsound).
- The Boomerang keeps guitarix's values and the GCB-95's first taper and travel
  estimate (10 % at mid rotation, 3..97 % of the pot): no measurement was found.
  Its base-to-tank resistor (R2) is 4.7k as on Maestro's schematic; units with 1.5k
  are reported too (freestompboxes.org thread 18099), and one forum post claims 1k.
- Inductor losses where no measurement checks them (Boomerang, Bad Horsie 2): the
  copper (40 ohm measured on a Boomerang coil; 12 ohm printed on Morley's drawing)
  plus 55 ohm of core loss, the typical value in the LCR-meter data behind the
  GCB-95's calibration (33..96 ohm over ten inductor types). An estimate; the fitted
  models (GCB-95, V847) show that the loss matters: without it heel Q is 2..3x too high.
- The Maestro Boomerang has the most resonant heel (Q 18, +35 dB; Q 33 without core loss).
- The circuits' levels differ by up to ~10 dB (the Boomerang loudest, 8.4 dB above the
  GCB-95). The plugin evens them out with a fixed gain after each circuit
  (`WahModel::levelTrimDb`), so every model plays about as loud as the GCB-95 over the
  pedal's travel; the engine, and so the SPICE validation, stays the bare circuit.

The Morley Bad Horsie 2 was transcribed from Morley's Rev A engineering print (twice,
independently, and the two netlists matched; source in `badhorsie2.lib`). It is the
first model with op-amps: the engine models a TL074 section as voltage-controlled
sources with a diode clamp on the output (`DKCircuit::addVcvs`, `addClamp`), the same
macro as the SPICE file. Caveats:

- The LDR's resistance range (1k..1M) and its law over the pedal travel (exponential)
  are assumptions: the print gives no value.
- Contour mode is its own model, `badhorsie2contour`: the wah through U2B, a second
  resonant filter whose peak the CONTOUR knob moves (P1, 470 Hz to 3.3 kHz). It is the
  first model with an extra knob (`WahModel::knobName`, `Wah::setKnob`). Its WAH LEVEL
  knob (P2, about 8 dB of level) is fixed at minimum: OUTPUT LEVEL does the same. Its
  `peakHz` is the wah's own, so the display and responses follow the moving peak. With
  CONTOUR fully up its error against SPICE grows with the sharp 3.3 kHz peak: 0.6 dB
  below 8 kHz at 96 kHz (0.14 dB at 192 kHz), against 0.3 dB with the knob lower.
- The optical on/off switch is left out (the wah is always engaged), and the JFET
  switch is reduced to F1's on-resistance, from a guessed 2N5484 card.
- About three times the GCB-95's CPU (10 % of one core at 96 kHz in `wahtool bench`).

## GCB-95 findings

- Across the pot the peak runs from **~2.2 kHz to ~410 Hz**, matching an independent
  LTspice analysis (~2.1 kHz and ~430 Hz). The pedal uses 470 Hz (heel) to 2.16 kHz (toe).
- The inductor's losses set the heel's Q. An ideal inductor gives Q 22 at the pot's end
  stop; with its measured losses (100 ohm in series, below) Q rises from ~2.7 (toe) to
  ~8 (heel), and peak gain is +16 to +19 dB.
- Calibration without a pedal (`plugins/wahlab/reference/fit_gcb95.py`, `out/gcb95/fit.txt`, `fit_ccrma.png`)
  uses two published measurements:
  - CCRMA's response of a real GCB-95 at heel, middle and toe (J. O. Smith, "Digitizing
    the CryBaby"). The circuit matches the shape of all three curves within about 1 dB
    (as read off the figures) with the inductor's losses, against 2 dB without them at the
    heel. Fitted: 100..150 ohm of series loss, and the pedal mapping (an audio taper with
    20 % at mid rotation, the rack turning the pot through 1..89 % of its travel), which
    puts the peaks at 472, 868 and 2168 Hz against 470, 860 and 2275 Hz measured.
  - LCR-meter data of Dunlop inductors from the GCB-95's era (pedalpcb.com thread "Wah
    inductors: no hype, just measurements"): 15..18 ohm of copper, but 60..110 ohm of
    series loss at 400 Hz once the core's losses are counted.
  The model uses 100 ohm, where both agree.
- The transistors' current gain hardly changes the response
  (`out/gcb95/hfe_sensitivity.png`), so the passive parts set the sound.
- The MPSA18 is National Semiconductor's SPICE card (`core/spice/transistors.lib`,
  source in its comment). It replaced a card written from memory: the response moved by
  under 0.05 dB and the harmonics by under 0.3 dB (GCB-95 and V847), because the wah runs
  its transistors at 0.2..0.4 mA, where both cards have a current gain of about 700..800.
- The input buffer of later revisions doesn't change the filter; it only changes how
  the pedal loads the guitar. Unbuffered, the pickup's inductance and the 68k input
  roll off the highs.
- The netlist was cross-checked against three independent ones in `plugins/wahlab/reference/collected/`:
  LiveSPICE's GCB-95 (pin by pin, with `plugins/wahlab/reference/livespice_net.py`), camilotejeiro's
  clone and guitarix's `wahwah.sch` (values). The wah core matches all three part for part.
  They differ only in the input buffer (LiveSPICE: 1.8 MΩ instead of 1 MΩ base bias, one
  transistor instead of a Darlington; not in the plugin's model), the MPSA18's current
  gain (Bf 236 and 1430 against the vendor card's 2365: within 1 dB, Q within 0.5;
  LiveSPICE's 236 looks like that card's "2.365K" misread), Q2's emitter resistor
  in the clone (470 instead of 390 Ω), and guitarix's supply (8.15 V: same filter, about
  15 % less headroom before clipping).

## Real pedals measured

Besides CCRMA's GCB-95, Helmholtz's bench measurements in the music-electronics-forum.com
thread 923600 (analyzer plots, 0.1 Vrms in) were read back from the plots' pixels;
`plugins/wahlab/reference/measured.py` holds the numbers and checks the models against them
(`out/measured.txt`):

- **Vox V847**, whose circuit is the GCB-95's but for two resistors: heel 488 Hz, Q 7.9,
  toe 2196 Hz, Q 2.5. The model, with the GCB-95's 100 ohm of inductor loss, gives Q 7.8
  and 2.7 there, so a second real pedal confirms that loss (an ideal inductor gives ~20).
  Changing R2 from 1.5k to 2.2k raised the measured heel peak by 1.4 dB; the model, 1.6 dB.
  The model's peaks are 1..2.5 dB lower than measured; the heel is ~1 dB below the toe in
  both (CCRMA's 22 dB difference is not reproduced by any measurement here).
- **Sola Sound (Colorsound) wahs**: heel 324 Hz, toe 2.22 kHz (stock), and a 1977 original
  at 299 Hz..1.96 kHz. The toe is set by L1 and C7 alone (every other part moves it by
  1 % or less), which the 1977 variant's changes don't touch: the two units' toes differ
  by ±6 % from part tolerances, and the model's 2.09 kHz is their geometric mean. Its heel
  Q (14) sits between the two units' (7, measured while distorting, and 19).
- Helmholtz gives typical Q values for these wahs of 8..11 at the heel and 2.3..3.3 at
  the toe: the GCB-95 model has 7.8 and 2.7.
- The GCB-95's supply is 9 V with a 9.1 V zener across it and no series diode
  (GuitarPCB's GCB-95 analysis), so the models keep 9 V; guitarix's 8.15 V has no source.

## Open points

- The data behind the calibration are one measured pedal and LCR readings of loose
  inductors: a fit to a typical pedal, not to every pedal (pots and inductors vary).
- The inductor's losses are one fixed resistor, on purpose. The meter data split them
  into copper (12..18 ohm), a part growing with frequency (12..27 ohm per kHz) and a flat
  part (43..57 ohm at the meter's 0.6 V), which looks like core hysteresis and would
  then shrink with the voltage across the coil. A level-dependent model of that was
  tried (SPICE, December 2026) and dropped: the transistors clip before the coil sees
  more than ~0.15 V (3 V in, at the heel), so it gives 30..43 ohm, a heel Q near 12,
  where the real pedal measures ~8. Over the levels this circuit reaches, the loss acts
  as a fixed ~100 ohm; whatever makes it level-dependent, it is not audible here.
  The inductance varies with level and frequency too (the meters read 0.62..0.70 H on
  these coils, where the schematic says 0.5 H).
- The 500 mH inductor stays as drawn: at 0.65 H the toe would stop near 1.9 kHz, below
  CCRMA's measured 2.3 kHz. With 0.5 H the toe still falls 5 % short of it.
- CCRMA's heel peak is ~22 dB above its toe peak; the circuit gives about the same
  height at both. The figures' levels may not be comparable, so only shapes are fitted.


## FuzzLab: Fuzz Face, silicon

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `fuzzface_si` | Si Face | Fuzz Face, silicon | Fuzz Central's schematic | BC109C (BC108C, BC109, BC183L, BC209C in the pedals) |

- Circuit: Fuzz Central's "Fuzz Face NPN Silicon" schematic
  (https://fuzzcentral.ssguitar.com/fuzzface.php): the germanium original with NPN
  transistors on +9 V, the electrolytics reversed and the 470 ohm at the top of Q2's collector
  load made 330 ohm. The output is taken from between that resistor and the 8.2k, not from
  Q2's collector, so the pedal's output is low (about 0.25 V peak with Volume up).
- Transistor gain: the BC109C card (hFE 677) stands for the BC108C-class parts the silicon
  pedals used. With the stock resistors, the bias needs that much gain: Q2's collector sits at
  3.4 V. Fuzz Central gives 70 and 120 as gains to select for Q1 and Q2, but with this
  circuit's values those saturate Q2 (1.1 V on its collector) and the pedal sputters. Builders
  who select low-gain parts change the resistors (or add a trimmer) to match.
- Cleanup: with a passive guitar, turning its volume down cleans the sound up (10 mV in at
  guitar volume 1/4: no measurable distortion), because the pedal's input impedance is low
  against the guitar's volume pot. With a buffer or a line source in front, it stays a square
  wave at any level, as the real pedal does.
- Validation (`plugins/fuzzlab/reference/out/fuzzface_si/validation.txt`): the engine is within 1.6 % RMS of
  SPICE in the time domain (same transistor model), harmonics within 0.1 dB.

## PhaseLab: Phase 90

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `phase90` | Phase 90 | MXR Phase 90, Script (1974) and Block logo | General Guitar Gadgets' trace | four 2N5952 JFETs, a matched set; 2N3906 (2N4125 in the pedal) |

- Circuit: General Guitar Gadgets' trace of the Script version (schematic "MXR Phase 90",
  2015, https://generalguitargadgets.com/effects-projects/phase-shifters/mxr-phase-90-script-logo),
  which also shows R15, the Block version's feedback resistor. Its terms forbid serving the
  drawing elsewhere: only its values and designators are used here. The topology is the one
  Eichas et al. model (DAFx-14, "Physical modeling of the MXR Phase 90 guitar effect pedal"):
  an input buffer, four all-pass stages whose resistance is a JFET's channel, and a PNP stage
  that mixes the shifted signal with the dry one. The LFO is an LM741 relaxation oscillator
  whose output, smoothed by R18, R17 and C10, drives the four gates together.
- Mode: Script is R15 left out; Block puts R15 (22k) from the last stage back into the second.
  The feedback raises peaks of about 9 dB between the notches and makes the second notch
  shallow (about -8 dB instead of -40): the Block version's more resonant sweep.
- Left out: the supply filter and the bypass switching. The bias line (a 5.1 V zener behind
  10k, bypassed by 10u) is an ideal 5.0 V source, what GGG measured on their replica.
- JFETs: no measured 2N5952s were found, so the card takes the middle of the data sheet's
  ranges: pinch-off -2.5 V (-1.3 to -3.5), Idss 6 mA (4 to 8), which puts gfs at 4.8 mS (2 to
  6.5). MXR selected matched sets; the model spreads the pinch-off by 20 mV from the first
  stage to the last. All three are part values in the Guts panel: real units differ, and
  where the sweep sits depends on them.
- The trimmer (R22, 250k): it sets the gates' bias, so it sets where the sweep sits against the
  JFETs' pinch-off, and builders set it by ear. The model's 103k (wiper to ground) puts the
  bottom of the swing (2.51 V on the gates at Speed 5) just at pinch-off (5.0 - 2.5 V): the
  notches then sweep from about 70 to 900 Hz and from 420 Hz to 5.2 kHz.
- LFO: from 0.13 Hz with Speed at 0 to 10 Hz at 10 (0.40, 1.17 and 3.4 Hz at 2.5, 5 and 7.5),
  through the 500k reverse-audio Speed pot. The gates swing 0.33 V slow and 0.14 V at 10 Hz,
  where C10 filters more of the oscillator. The swing rises over 52 to 60 % of each cycle;
  Eichas et al. measured the falling edge as the longer one on their unit. That is not
  resolved: their LFO's parts may differ, or the real op-amp's slewing.
- Validation (`plugins/phaselab/reference/out/phase90/validation.txt`): the engine is within
  0.6 % RMS of SPICE in the time domain (same JFET and transistor models), harmonics within
  0.2 dB; its notches within 1 % to 5 kHz; the LFO's rate and swing match exactly.
- Not yet checked against a real pedal: the sweep's range and the LFO's shape are the
  circuit's with mid-range JFETs; recordings of a real unit are the next reference.

## PhaseLab: Phase 45

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `phase45` | Phase 45 | MXR Phase 45 (1976) | General Guitar Gadgets' trace | two 2N5952 JFETs, a matched pair (GGG's kit: 2N5485s) |

- Circuit: General Guitar Gadgets' trace (schematic "MXR Phase 45", version 2012January13,
  https://generalguitargadgets.com/effects-projects/phase-shifters/mxr-phase-45/); only its
  values and designators are used here. An input stage with a gain of 1.5 (IC1a), two all-pass
  stages (IC1b, IC2a), and the dry and shifted signals mixed through two 10k resistors (R9,
  R10) and out through C4. Two stages turn the phase by 360 degrees: one notch, where the
  Phase 90's four make two. The op-amps are TL072s.
- The JFETs are linearized: each gate gets half the drain-source voltage, from a divider on the
  drain (R12 and R14, R13 and R15, 10k each) through C5, C6 (10n), on top of the LFO's bias
  through R17, R18 (470k). Half the drain voltage on the gate cancels the square law's bend, so
  the channel stays a resistor however far the signal swings: at 0.3 V the Phase 45's third
  harmonic is 63 dB under the fundamental, the Phase 90's 14 dB. The divider also sits across
  each JFET: with the JFET pinched off, the stage still has 20k, which sets the bottom of the
  sweep (170 Hz with C2, C3 47n).
- The bias line: a 4.7 V zener (1N5230) behind 10k, which GGG measured at 4.0 V on their
  replica (the zener at about half a milliamp, far below its 20 mA test current). The model
  takes 4.0 V; it is a Guts row, 3.5 to 4.7 V, as real zeners differ.
- The trimmer (R26, 250k): set, like the Phase 90's, so that the bottom of the swing (1.50 V
  on the gates at Speed 5) is at the model JFETs' pinch-off (4.0 - 2.5 V): 59k from the wiper
  to ground. The notch then sweeps from 170 Hz to 2.75 kHz. GGG lists "about 2.2 V" on the
  gates for their kit's 2N5485s, whose pinch-off differs; their instructions say to set the
  trimmer by ear.
- LFO: the Phase 90's oscillator, centred on half the supply (R21, R23, R22) rather than the
  bias line, with C10 10u and R24 7k5: from 0.14 Hz with Speed at 0 to 7.9 Hz at 10 (0.43,
  1.24 and 3.3 Hz at 2.5, 5 and 7.5). The gates swing 0.44 V slow and 0.16 V at 7.9 Hz,
  rising over 50 to 56 % of each cycle.
- Level: 2.8 dB quieter than the Phase 90 (`phasetool loudness`); the plugin trims it up.
- Validation (`plugins/phaselab/reference/out/phase45/validation.txt`): the engine is within
  0.2 % RMS of SPICE in the time domain, harmonics within 0.1 dB, the notch within 2 % (the
  step of the frequency grids it is read from) and the gain within 0.5 dB, the LFO's rate and swing exact.
