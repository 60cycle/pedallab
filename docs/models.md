# How the models were made

The research behind each of WahLab's wah models, and FuzzLab's fuzzes, PhaseLab's phasers and
CompLab's compressors, SpringLab's reverbs and EchoLab's echoes at the end: where each circuit comes from, what was changed to match real pedals, and what is still an estimate. The [README](../plugins/wahlab/README.md#how-the-models-were-made)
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
- About one and a half times the GCB-95's CPU (1.8 % of one core at 96 kHz in `wahtool bench`).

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

## FuzzLab: Fuzz Face, germanium

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `fuzzface_ge` | Ge Face | Fuzz Face, germanium (1966-69) | R.G. Keen, Fuzz Central, Silicon Chip, Dempwolf | two NKT275s, derived from a measured OC44 |

- Circuit: the Si Face's circuit with the polarity reversed: two PNPs on a positive-ground 9 V
  battery. R.G. Keen (http://www.geofex.com/Article_Folders/fuzzface/fftech.htm), Fuzz Central
  (https://fuzzcentral.ssguitar.com/fuzzface.php, with a photo of an original board), Silicon
  Chip (December 2024) and Dempwolf's 2012 dissertation (Table 8.2) agree on every value. Keen's
  text gives 0.1u for C3, but his schematic and the original board have 0.01u. He also gives
  "330 or 470" for R2: 470 is the germanium version's and 330 the silicon one's. The output is
  taken from the R2-R3 junction, as on the Si Face. The designators are ElectroSmash's.
- Transistors: the originals used Newmarket NKT275s. No data sheet or SPICE model of that part
  was found, so its card is derived (`core/spice/transistors.lib`). The curve shapes come
  from the measured OC44 (Range 66, below). Gain and leakage are set for a pair selected the way
  Keen describes: his tester reads a gain of about 100 (his sweet spot is 80 to 110) and about
  100 uA of leakage ("100uA is common"). Those values were not fitted to the circuit, but they
  bias it inside the builders' windows: Q1's collector sits at -0.62 V (Keen: about half a
  volt; ElectroSmash: -0.5 to -0.7) and Q2's at -4.85 V (Fuzz Central: -4.5 to -5).
- Speed: the NKT275 is a slow audio transistor, not an RF one like the OC44. A parts list
  (https://www.littlediode.com/components/NKT275.html; no maker's sheet was found) gives fT as
  0.5 MHz and also as at least 1.0 MHz, and Cc as 60 pF. The model takes fT 0.75 MHz, in line
  with the OC71's 0.6 and the OC75's 0.9 MHz, and Cjc 60 pF. That speed softens the clipping's
  edges.
- Cleanup: with a passive guitar's volume at 5 and 30 mV in, the third harmonic is 46 dB
  below the fundamental. From a line source with Fuzz up it is 11 dB below even at 3 mV.
- Guts: each transistor's gain and leakage, their fT and R2. Real units differ in all of them.
- Level: 1.9 dB louder than the Si Face at the starting knobs (`fuzztool loudness`); the
  plugin trims it down.
- Validation (`plugins/fuzzlab/reference/out/fuzzface_ge/validation.txt`): the engine is within
  12.8 % RMS of SPICE in the time domain (same transistor model). The fundamental is within
  0.3 dB and the harmonics within 5 dB. The worst cases are 100 to 300 mV from a line source,
  where the output squares up with very steep edges. Most of the error is in the edges' timing,
  where an edge falls between two samples (`dsp_vs_spice_transient.png`). With the guitar in
  front, the engine is within 1.1 % RMS and 0.8 dB.
- Not yet checked against a real pedal: the NKT275 card is an estimate, from no measured part.

## FuzzLab: Rangemaster

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `rangemaster` | Range 66 | Dallas Rangemaster treble booster (1966) | R.G. Keen's trace of two originals | OC44, measured |

- Circuit: one germanium PNP on a positive-ground 9 V battery. The small input cap makes it a
  treble booster. Sources: R.G. Keen's article, traced from two original units
  (http://www.geofex.com/Article_Folders/rangemaster/atboost.pdf), Fuzz Central
  (https://fuzzcentral.ssguitar.com/rangemaster.php), ElectroSmash's analysis, and Holmes et
  al. (DAFx-17), who measured an OC44 in this circuit. All of them agree on 470k, 68k, 47u, 10n
  and the OC44. There is no separate collector resistor: the Boost pot (VR1, 10k audio) is the
  collector load, and the output comes from its wiper. The designators are ElectroSmash's; VR1
  is a label added here.
- Values the sources differ on: C1 is Keen's "nominally 0.005uF" (4.7n in Holmes and in
  kits). Keen treats both bias resistors as select-on-test values: R2 is 27k to 82k, 68k here.
  He also names 4.7k for the emitter (R3) once; every other source gives 3.9k, used here. Some
  originals had a 22k Boost pot.
- Left out: C4 (47u across the battery: the supply is ideal).
- Transistor: the OC44 card is measured (Holmes, Holters and van Walstijn, DAFx-17,
  https://www.dafx17.eca.ed.ac.uk/papers/DAFx17_paper_28.pdf, Table 1). It is fitted to a
  vintage OC44's Gummel and common-emitter curves at Ib 3 to 50 uA, the Rangemaster's range.
  It reproduces the Mullard sheet: Icbo about 0.3 uA (typical 0.5). Its speed is from the
  sheet: alpha cut-off 15 MHz and C_b'c 10.5 pF. Q1's collector sits at -6.6 V and its emitter
  at -0.95 V (0.24 mA).
- Response: from a line source with Boost full and 100 mV in, the gain is about 18 dB at 220 Hz,
  29 dB at 1 kHz and 31 dB at 3 kHz. At 3 mV it is clean (H2 45 dB down); at 500 mV and 1 kHz
  it clips (H2 6 dB down).
- Guts: the gain, leakage and fT, and the two select-on-test resistors R2 and R3, which set
  the bias.
- Level: a clean booster's level follows its input. It plays as loud as the Si Face with the
  riff at 0.25 V peak (`fuzztool loudness`), so about 7 dB quieter at 0.1 V and 5 dB louder at
  0.5 V.
- Validation (`plugins/fuzzlab/reference/out/rangemaster/validation.txt`): the engine is within
  0.4 % RMS of SPICE in the time domain (same transistor model), harmonics within 0.4 dB.
- Not yet checked against a real pedal: the response has the shape of Keen's measured
  original, but about 3x its gain (his test conditions are unknown).

## FuzzLab: Tone Bender MkII

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `tonebender_mk2` | Bender II | Sola Sound Tone Bender Professional MkII (1966), OC75 large board | Fuzz Central, vero-p2p, forum traces of originals | three OC75s, fitted to an original |

- Circuit: a booster (Q1) into a Fuzz Face pair (Q2, Q3): three germanium PNPs on a
  positive-ground 9 V battery. Sources: Fuzz Central
  (https://fuzzcentral.ssguitar.com/mkII.php), vero-p2p's table of values
  (https://vero-p2p.blogspot.com/2022/10/tone-bender-mkii-component-values-table.html), the
  freestompboxes MkII thread (t=920), and the D*A*M forum (t=7185), which has the voltages and
  transistors of original units. The designators are vero-p2p's (the Sola boards are unmarked
  vero).
- Version: the OC75 units have 10k on Q1's base (R1) and 47k on Q2's collector (R3). The
  1967-68 OC81D units have 100k for both, and Fuzz Central's drawing is one of those.
- Q1 gets no bias from the rail: its own leakage, through R1, sets its current. The output is
  taken between R5 and R4, not at Q3's collector. C1 (10n, input to ground) was 15n on early
  Vox units and is missing on some.
- Left out: R7 (a 100 ohm on the earliest units, placement unknown) and C6 (the supply filter:
  the supply is ideal).
- Transistors: no published OC75 card exists, so this one is derived
  (`core/spice/transistors.lib`). It is an Ebers-Moll fit of Is and Br to the DC voltages of
  one original 1966 unit's Q1 ("Stu" on the D*A*M forum, t=7185). Bf is the Mullard data book's
  typical 90; real sets measure 60 to 210. Without being fitted to them, the card predicts
  Icbo of about 4.3 uA (Mullard: typical 4.5 uA), the 200 to 600 uA of Iceo builders measure
  on OC75s, and Q2's and Q3's measured currents within 10 %.
- Speed: the alpha cut-off is Mullard's 900 kHz, so the common-emitter cut-off is about 8 kHz:
  the gain falls inside the audio band. Cjc is the OC71's 40 pF: the OC71 is the same
  construction with less gain, and no OC75 figure was found.
- Guts: the three gains, Q1's leakage, Q2's and Q3's leakage, and fT. Leakage can't go below
  the 4.3 uA that the card's Is and Br give.
- Level: 2.8 dB louder than the Si Face at the starting knobs (`fuzztool loudness`); the
  plugin trims it down.
- Validation (`plugins/fuzzlab/reference/out/tonebender_mk2/validation.txt`): the engine is
  within 5.7 % RMS of SPICE in the time domain (same transistor model), harmonics within
  0.8 dB. The error is in the clipping edges' timing, as on the Ge Face.
- Not yet checked against a real pedal: the OC75 card is fitted to one unit's voltages, and
  real OC75s differ in gain by more than 3x.

## FuzzLab: Big Muff Pi V3

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `bigmuff` | Muff 77 | Big Muff Pi V3 (red/black, EH 3003 board, about 1977-78) | ElectroSmash, checked against Kit Rae's trace | four 2N5088s (BC239 in the pedal) |

- Circuit: four NPN stages on +9 V: an input booster, two clipping stages with antiparallel
  1N914s from collector to base, the passive tone stack and an output recovery stage. EHX
  numbers the stages from the output: Q4 is the input booster, Q1 the output stage.
- Source: ElectroSmash's schematic and parts list
  (https://www.electrosmash.com/posts/big-muff-pi-analysis/), checked against Kit Rae's trace
  of the most common V3, "V3 76#3"
  (https://www.bigmuffpage.com/images/schematics/KR_1976_V3_No3_schematic.jpg). They agree on
  31 of the 35 fixed parts, the pots, the diodes and the topology. They differ on the collector
  loads R13, R18 and R11 (ElectroSmash 10k, Kit Rae 15k) and on C1 (1u, 10u). Kit Rae lists
  both as real V3 variants. The model follows ElectroSmash.
- Left out: the supply filter (R27 100 ohm, C14 about 430u, on the adaptor's path only).
- Transistors: the BC239s are National's 2N5088 card, a listed equivalent. Q4's collector sits
  at 7.2 V, the clipping stages' at 4.3 V and Q1's at 4.4 V.
- Guts: the gain of all four transistors, the three collector loads together (Kit Rae's 15k is
  in range), and the diodes' knee.
- Level: 12.9 dB louder than the Si Face at the starting knobs (`fuzztool loudness`); the
  plugin trims it down.
- Validation (`plugins/fuzzlab/reference/out/bigmuff/validation.txt`): the engine is within
  4.2 % RMS of SPICE in the time domain (same transistor model). Where the stages clip, the
  odd harmonics are within 0.1 dB. The even ones come from small asymmetries and sit 27 dB or
  more below the fundamental; they differ by up to 13 dB. Nearly clean (Sustain at 0, 10 mV
  in), every harmonic is 50 dB or more down, and there the two differ more.
- Not yet checked against a real pedal: the 2N5088 card stands in for the BC239s, and the
  stages' bias depends on the gain.

## FuzzLab: Octavia

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `octavia` | Octavia | Tycobrahe Octavia (1973-76) | Jeorge Tripps' trace of three originals | MPSA18, two MPS6519s; 1N34A diodes; Xicon 42TM022 transformer |

- Circuit: Tycobrahe's copy of a 1968-69 Roger Mayer Octavia: a fuzz stage, then a transformer
  and two germanium diodes as a full-wave rectifier, which gives the octave up. Positive
  ground, 9 V battery. Sources: Jeorge Tripps' trace of three original units ("Octavia /
  Tycobrahe Engineering", 1995/2004, https://www.diystompboxes.com/pedals/schems/Octavia.pdf;
  his designators, so his Q3 is the input transistor). Also Tycobrahe's own drawing
  (https://qsl.net/wc6w/wc6wvint/images/fr411c.gif), Fuzz Central
  (https://www.fuzzcentral.ssguitar.com/octavia.php), and the Chicago Iron reissue's parts and
  voltages (https://www.diystompboxes.com/smfforum/index.php?topic=39466.0). All of them agree
  on the passive values.
- Q3 runs inverted, as in the originals (Tycobrahe, Tripps, Chicago Iron): its collector lead
  goes to R7 and its emitter lead to R5. It works at the MPSA18's reverse gain (Br about 5),
  which the Chicago Iron voltages show. Most clones turn it round.
- C4 is 100u (25u in R.G. Keen's trace, 125u in the Mayer unit). The Boost pot is 1k linear,
  its wiper tied to ground, so only one side of it is in circuit.
- T1: the original's part is unidentified. The model uses the Xicon 42TM022 that the reissue
  and most clones use: 600 ohm CT to 1.5k CT, 1.725 turns per turn, 45 and 65 ohm DC
  resistance. Xicon publishes no inductance. The magnetizing inductance, 0.25 H, is what
  builders measured on its 600 ohm winding: 261 mH (Jack Orman), 252 mH (DIYstompboxes) and
  195 mH at 1 kHz (electrokit). The coupling is close to 1. There is no leakage inductance and
  no core saturation, in the engine or in SPICE.
- Diodes: Tycobrahe draws 1N270s; the clones use 1N34As. The 1N34A card is fitted from 1 to
  100 uA, where the Octavia runs it, to Ben Tongue's measurements of six units: Vf is 106 mV
  at 10 uA. Published cards are far off at these currents. Germanium diodes leak about as much
  backwards as the rectifier passes forwards into the Volume pot, so each has a 1.5M resistor
  across it: the median of measured 1N34As (5.3 uA at 8.5 V).
- The rectifier has no output capacitor, so the plugin takes DC off the output at 5 Hz, as an
  amp's input would.
- Guts: T1's inductance, the diodes' leakage and Is, Q3's reverse gain, Q1's and Q2's gain, and
  C4.
- Level: the transformer's swing makes it 21.5 dB louder than the Si Face at the starting knobs
  (`fuzztool loudness`); the plugin trims it down.
- Validation (`plugins/fuzzlab/reference/out/octavia/validation.txt`): the engine is within
  1.9 % RMS of SPICE in the time domain (same transistor model) at 1 V and 1 kHz, and within
  1.4 % in every other case. The harmonics are within 0.2 dB.
- Not yet checked against a real pedal: the transformer is an estimate, since the original's
  is unidentified. The diodes also vary: Is differs by 4x across the six measured units.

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

## PhaseLab: Uni-Vibe

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `univibe` | Uni-Vibe | Shin-ei Uni-Vibe (1968, sold by Univox) | R.G. Keen's NeoVibe, fitted to Darabundit et al.'s measurements (DAFx-19) | 2N5088 and 2N3904s (the original's 2SC539 and 2SC828) |

- Circuit: R.G. Keen's NeoVibe (geofex.com, with his "The Technology of the Univibe"), a copy
  of the original "as manufactured by Unicord"; only its values and designators are used here.
  Checked against the drawing of an original in Darabundit, Wedelich and Bischoff, "Digital
  grey box model of the Uni-Vibe effects pedal" (DAFx-19, CC BY 3.0). A preamp (Q1 to Q3, a
  gain of 2.5, Q3 giving the signal in both phases), four phase stages and Q10 buffering them
  into the mixer. Each stage is a Darlington whose collector and emitter drive the next input,
  through a capacitor and through an LDR and 4.7k: an all-pass whose frequency the LDR sets.
  The capacitors differ (15n, 220n, 470p, 4.7n), so the notches sit apart and move unevenly.
  VIBRATO takes the shifted signal alone, CHORUS mixes it with the preamp's: the notches.
- Supplies as DAFx-19 gives them for the original: 17 V for the audio path, 21 V for the LFO
  and the lamp (ideal sources here; the original's are half-wave rectified and filtered).
  Volume is at full, its 100k track the load.
- The lamp and LDRs (`core/dsp/Optics.h`): the filament heats with its power and cools by
  radiation (T^4), its resistance as T^1.2; its light at 550 nm, a CdS cell's peak, by Wien's
  law. Each LDR's resistance goes as light^-gamma, behind a 47 ms rise (conductance up) and a
  5 ms fall. The lamp is the original's 28 V 40 mA bulb (Keen), its thermal time constant
  20 ms. All are Guts rows: lamps and LDRs differ from unit to unit, which is why builders
  select them.
- Where Keen and the originals differ: Keen's speed legs R42 and R43 are 4.7k, which tops the
  LFO out at 4.3 Hz; originals have 4.7k or 1.8k to 2.2k (the Forum-Vibe board's notes: 1k8,
  "can use 1k5 to 2k"), and DAFx-19's unit reached 7.6 Hz. The model has 2.2k.
- R50, Q13's base to ground, is select-on-test: Keen lists 47k, 100k to 330k, or none, chosen
  until the trimmer TR1 gives the right glow. The model leaves it out and sets TR1 to 0: the
  brightest idle this driver gives the lamp, 21.7 mA (1550 K). With R50 at 47k and TR1 at 82
  ohm the idle is 15.2 mA, and no fit to DAFx-19's LDRs holds (it needs LDRs with no lag and a
  gamma of 0.35).
- The fit: DAFx-19's Table 1 gives each LDR's range and mean on their unit, over its knobs;
  their Figure 8 gives LDR1's swing at 4 Hz. The lamp is the circuit's; the LDRs' sensitivity
  and gamma, and the shared rise and fall, are fitted to these (Nelder-Mead over the lamp's
  current from the engine, Speed 0 to 10 and Intensity 1 to 10):

  | LDR | DAFx-19 min / max / mean | Model |
  |---|---|---|
  | 1 | 12.7k / 2.79M / 405k | 16.1k / 4.22M / 248k |
  | 2 | 6.86k / 2.59M / 233k | 7.53k / 3.04M / 146k |
  | 3 | 7.69k / 3.32M / 290k | 8.41k / 3.92M / 182k |
  | 4 | 6.22k / 4.16M / 240k | 6.52k / 4.59M / 185k |

  LDR1 at 4 Hz and full Intensity: 26k to 974k (Figure 8: about 30k to 1.25M). Not fitted, and
  so a check: at their Figure 9's setting (1.9 Hz, Intensity 7) the notches sweep from about
  250 Hz to 6 kHz, as in their noise spectrogram. A 12 V 25 mA bulb fits about as well, but its
  notches stop at 4.4 kHz.
- LFO: a phase-shift oscillator around the Darlington Q11/Q12, SPEED (100k dual, reverse audio)
  in two of its legs. From 0.86 Hz with Speed at 0 to 7.9 Hz at 10 (1.3, 2.3 and 4.3 Hz at
  2.5, 5 and 7.5), with Intensity at 10; the rate moves a little with Intensity (7.3 Hz at
  Speed 10 with Intensity 1). Its swing grows with the rate, which Keen notes as an oddity of
  this oscillator, perhaps meant to make up for the lamp's lag: at Speed 0 the lamp swings only
  16 to 26 mA, and the swing takes about 15 s to build up from the start. INTENSITY (50k
  linear) takes part of the swing to the lamp driver Q13.
- Level: 1.5 dB quieter than the Phase 90 (`phasetool loudness`); the plugin trims it up.
- The engine splits the audio path in two circuits (development.md, PhaseLab).
- Validation (`plugins/phaselab/reference/out/univibe/validation.txt`): the engine is within
  0.11 % RMS of SPICE in the time domain, harmonics within 0.3 dB; the response within 0.11 dB
  but on the slope of a 7.8 kHz notch, which needs every LDR at 10k, brighter than the lamp
  makes them (1 dB, the trapezoidal rule's warping); the LFO's rate exact, the lamp's current
  within 0.01 mA and the LDRs' extremes within 0.02 %.
- Not yet checked against a real unit's sound. The LDR fit stands on one unit's measurements,
  and DAFx-19 expect units to differ.

## PhaseLab: Small Stone

| id | Menu name | Based on | Source | Transistors |
|---|---|---|---|---|
| `smallstone` | Small Stone | Electro-Harmonix Small Stone, Issue J | General Guitar Gadgets' drawing of an Issue J (JD Sleep, 2007) and their project notes | CA3094s (an OTA and a Darlington on one chip; EHX's are house-marked EH1048), 2N5088, 2N5087s |

- Circuit: General Guitar Gadgets' drawing, with the Issue J values from their notes; only
  its values and designators are used here. A preamp (Q1 and Q2, a gain of 2), four phase
  stages and a mixer that adds the preamp's output (R8, 30k) to the last stage's (R13, 27k).
  Each stage is a CA3094: its OTA drives its Darlington's base and a 6.8n capacitor from the
  stage's input, and takes its inverting input from the input and from the Darlington's output
  through 27k each, against 1k to Vbias. That is an all-pass whose corner is the OTA's
  transconductance over 28 C, and so its bias current. The four are alike, so the two notches
  move together, 5.8 to 1 apart. Each OTA sees about a thirtieth of the signal, and its tanh
  bends a few hundred millivolts in: the stages, not the preamp, make most of the distortion.
- The drawing labels the chips' pins 2 and 3 the other way round, as GGG's notes warn. Read
  as drawn, the stages are no all-passes and the LFO does not run; the model swaps them.
- COLOR (the Mode switch, down) has two poles. One feeds the last stage back to the preamp's
  input (R11, R12, R10 and C6), which peaks the response by about 5 dB between the notches
  and leaves the notches where they are: the dry path is inside the loop too. The other moves
  the LFO's thresholds apart, for a wider, slower sweep.
- The LFO: a fifth CA3094 (IC5) whose OTA charges C12 (33u) one way or the other, as the
  comparator Q3/Q4 says, at a current that RATE sets. Its Darlington follows C12 into the
  stages' bias pins (through R24, 100 ohm), and its collector draws the same current from the
  comparator's input (through R18): the sweep turns over at two bias currents. It is a
  triangle in C12's voltage, and so exponential in the bias current, since the bias pins are
  diodes: the notches glide evenly on a log scale. NORMAL sweeps the bias from 76 to 589 uA,
  the notches from 140 Hz to 1.05 kHz and from 800 Hz to 6 kHz; COLOR from 53 to 874 uA,
  95 Hz to 1.6 kHz and 550 Hz to 9 kHz.
- Rate: from 0.14 Hz (7 s) at 0 to 20 Hz at 10 (0.42, 1.3 and 4.2 Hz at 2.5, 5 and 7.5);
  COLOR about 0.7 times that, 0.095 to 14 Hz. The sweep's ends hardly move with the rate. The
  parts list gives RATE as a 1M log pot but not which way round it is wired. The model takes
  it reverse log, as the Phase 90's SPEED, which spreads the rate evenly over the knob.
- The CA3094 (Intersil's data sheet, FN598): the OTA's transconductance is 2.2 mS at 100 uA
  (1.65 to 2.75: a Guts row), and its bias pin a diode, 0.68 V at 100 uA. The OTA is a tanh of
  its input, the CA3080's law. Its output resistance and its output's limits are left out. The
  data sheet gives no data for the Darlington's transistors: they are 2N3904s here, with the
  chip's R1 (2k) and R2 (47k).
- Left out: the 470 ohm in Issue J's supply, which has no capacitor after it in the drawing.
  The supply is an ideal 9 V.
- Guts: the CA3094s' transconductance, R18 (where the sweep turns over), C12 (the LFO's rate)
  and R10 (how much COLOR feeds back).
- Level: 6.6 dB quieter than the Phase 90 (`phasetool loudness`); the plugin trims it up.
- The engine runs the audio path as one circuit, because COLOR's loop gain is near 1. Each
  stage's Darlington is one transistor fitted to the pair (development.md, PhaseLab).
- Validation (`plugins/phaselab/reference/out/smallstone/validation.txt`), against SPICE
  with the full Darlingtons, so the fitted transistor's error is part of what is measured:
  - Time domain: within 0.46 % RMS, harmonics within 0.5 dB above -100 dBV.
  - Response: within 0.2 dB with the notches up to 2 kHz. Above 4 kHz the error is on the
    notches' slopes, from the trapezoidal rule's warping: 0.9 dB at 400 uA and 1.4 dB at
    600 uA, the top of NORMAL's sweep. At 900 uA, which only COLOR reaches, it is 4.3 dB in
    NORMAL and 0.7 dB in COLOR.
  - LFO: the rate within 0.01 % at Rate 5 and 0.02 % at 10, the bias's extremes within 0.8 %.
- Not yet checked against a real unit's sound; no measurements of one found.

## PhaseLab: Tremulator

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `tremulator` | Tremulator | Demeter TRM-1 Tremulator, an optical tremolo | Tasa's drawing (2006, corrected by "monkeyxx"), which Effects Layouts and Tagboard Effects publish with their verified layouts; the pots from those layouts | LF442, LF351 and TL061 op-amps; a VTL5C1 vactrol (an LED and a CdSe cell in one package) |

- Circuit: the drawing's values and designators only. IC3, a gain of 2, then R15 and C5 into
  DEPTH: a 50k pot from the signal to the vactrol's cell, its wiper the output, the cell to
  ground. The LED lights the cell and the level dips. DEPTH sets how far: at 7 the output
  falls from +5.5 dB (the cell dark) to -2.7 dB (as bright as the stock trimmer lets the LED
  get), at 10 to -12.4 dB. The plugin's Depth knob is the pedal's, in the audio path.
- The LFO: IC2A a comparator with hysteresis and IC2B an integrator of its square wave, a
  triangle between thresholds R4/R8 of the square wave's swing. IC1 amplifies it 22 times
  into its rails and drives the LED through R17 and a 5k trimmer: dark at the bottom of the
  triangle, brightest at the top, with ramps between. The LED gets 1.8 mA at its peak with
  the trimmer at its middle, 5.7 mA at its stop and 1.0 mA at 5k. The trimmer is a Guts row.
- Rate: 0.96 Hz at Speed 0 to 20 Hz at 10 (1.3, 2.1 and 4.0 Hz at 2.5, 5 and 7.5). SPEED is
  B500k (linear) in the layouts. In series with R6 (33k) it sets the integrator's current, so
  most of the change is in the knob's top quarter. R3 returns IC1's feedback current into the
  LFO's half-supply reference (R5/R9 and C2). At the slow end the reference swings 0.85 V
  either way with it, which slows the LFO from the integrator's 1.2 Hz to 0.96.
- The VTL5C1 (PerkinElmer's data sheet): its LED a diode, 1 mA at 1.46 V and 10 mA at
  1.55 V. Its cell is a conductance that the LED's light frees and recombination takes back,
  alone and in pairs (`VactrolCell`, `core/dsp/Optics.h`; development.md, PhaseLab). Its
  three constants are fitted to the data sheet's resistance curve and its four response
  curves (on and off at 10 and 40 mA): within x1.13 RMS on the static curve, x1.6 RMS over
  all 64 points, the turn-offs within 20 %. Lit from the dark it starts faster than the data
  sheet's cell, 5.8k against 39k after 0.94 ms at 10 mA: a real cell's traps, which hold it
  back, are left out. Its sensitivity is the part's resistance at 1 mA, a Guts row: 20k, the
  data sheet's typical, puts it within 16 % of the typical curve from 0.5 to 37 mA.
- The cell's lag is the sound: it follows the LED within about 5 ms. At the slow end the
  cell goes from 7.3k to fully dark (48M) each cycle. At 20 Hz it no longer gets dark, 8.1k
  to 272k: the dip at Depth 7 shrinks from 8.3 dB to 7 dB.
- Left out: D1 and D2, back-to-back 4.3 V zeners across the square wave. They would hold it
  to about 5 V either side of the half supply, but on 9 V the op-amp reaches 3.1 V. Also left
  out: the reverse-polarity diode, the supply's filter and the footswitch's LED. The supply is
  an ideal 9 V.
- Guts: the trimmer (the LED's current), the VTL5C1's resistance at 1 mA and C1 (the LFO's
  rate).
- Level: 0.2 dB louder than the Phase 90 (`phasetool loudness`); the plugin trims it down.
- Validation (`plugins/phaselab/reference/out/tremulator/validation.txt`): the response
  within 0.001 dB with the cell held from 300 ohm to 30M; the time domain within 0.01 % RMS,
  harmonics within 0.1 dB above -140 dBV; the LFO's rate within 0.01 %, the LED's current
  within 0.01 mA, the cell's extremes within 0.02 %.
- Not yet checked against a real unit's sound; no measurements of one found.

## CompLab: Dyna Comp and Ross

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `dynacomp` | Dyna Comp | MXR Dyna Comp | The drawing on R.G. Keen's geofex.com as Nash Reilly entered it in LTspice, checked against Aion FX's Aurora documentation and Fuzz Central's Ross | CA3080, five 2N3904 |
| `ross` | Ross Comp | Ross Compressor, the grey one | Fuzz Central's drawing and parts list (Philip Bryant, 2004) without the parts it marks as added or changed | CA3080, five 2N5088 |

- Circuit: a follower (Q1), an OTA whose gain is its bias current, and a phase splitter (Q2)
  whose two outputs each turn a transistor (Q3, Q4) on at their peaks. Those pull C9 (10u) down;
  Q5 passes C9's voltage on through the Sensitivity pot (500k) and 27k as the OTA's bias
  current. A louder note: less current, less gain. C9 charges back through R18 (150k): the release.
- The signal reaches both of the OTA's inputs, one of them through the trimmer's 2k against 15k
  to an AC ground, so the OTA sees 2/17 of it (more above about 1 kHz, which the 1n at the output
  takes back). That keeps a guitar inside the tanh.
- The Ross is the same circuit with its bias lines filtered, 220p across the input, 2N5088s, a
  100k Level pot, and Sustain on a reverse-log pot where the Dyna's is linear.
- What it does (line source, 1 kHz, knobs at Volume 10, Sustain 6): the Dyna has 18.9 dB of gain
  for a quiet note and holds everything above about -28 dBV at -8 dBV; the Ross 32.7 dB, from
  about -40 dBV at -7. Sustain 10 raises that to 35 and 39 dB.
- Times, a step from -40 to -10 dBV and back, to within 1 dB: attack 18 ms and release 2.9 s
  on the Dyna, 9 ms and 2.7 s on the Ross, at Sustain 6.
- The CA3080: i = Iabc tanh(v / 2Vt), its output held within 1.2 V of the supply and 0.5 V of
  ground (Intersil's FN475). Its input currents (2 uA at 500 uA) are left out: they are what the
  trimmer balances, so 0.5 is a balanced pedal.
- Left out: Keen's additions (the input's pull-down, capacitors on Vbias and the supply), the
  footswitch, the supply's own sag.
- Guts: the trimmer, C9, R18 and the transistors' gain.
- Validation (`plugins/complab/reference/out/<id>/validation.txt`): from rest, so the attack is in
  every case, at 2 mV to 1 V, and a release: within 0.31 % RMS (Dyna) and 0.32 % (Ross), the level
  within 0.07 and 0.25 dB over any 10 ms, harmonics within 0.2 dB above -100 dBV.
- Not yet checked against a real unit.

## CompLab: Orange Squeezer

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `squeezer` | Squeezer | Dan Armstrong Orange Squeezer | General Guitar Gadgets' drawing of the original (JD Sleep), and the DC voltages they measured in theirs | two 2N5457, half a 4558, a germanium diode |

- Circuit: 82k and a JFET (Q2) to an AC ground divide the signal, an op-amp amplifies what is
  left 23 times, and a germanium diode charges C7 (4.7u) to its peaks. C7 is Q2's gate: a loud note
  turns the JFET on and the signal down. Q1 is a current source into a trimmer: Q2's source, and so
  how far the gate has to rise first.
- The JFETs and the trimmer are fitted to the measured voltages: a pinch-off of -2.3 V and an Idss
  of 5 mA (both inside the 2N5457's data sheet) with the trimmer at 4.2k give 2.61, 4.11 and 4.92 V
  where they measured 2.6, 4.0 and 4.7. Q2's gate does not fit: 0 V in the model, 0.6 V measured.
- What it does: 23.9 dB of gain up to about -30 dBV, then the output rises only from -6.1 to
  -2.3 dBV over the next 30 dB. Attack 31 ms, release 82 ms: the fast one of the three.
- The pedal has no knobs. VOLUME is its internal output trimmer; the threshold trimmer is a Guts row.
- Guts: the bias trimmer (R7), the JFETs' pinch-off and Idss, C7 and R12 (the release).
- Validation (`plugins/complab/reference/out/squeezer/validation.txt`): within 1.35 % RMS over a whole
  run, which is the attack's; 0.06 % once settled; the level within 0.25 dB over any 10 ms.
- Not yet checked against a real unit.

## CompLab: Diamond Compressor

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `diamond` | Diamond | Diamond Compressor CPR-1, the original of 2005 | [Aion FX's Quartz documentation](https://aionfx.com/app/files/docs/quartz_documentation.pdf) (v1.1.0, the guitar version), checked against [madbean's Rough Cut](https://madbeanpedals.com/projects/_folders/Compressor/pdf/RoughCut24.pdf) and WhiteKeyHole's trace ([La Revolution Deux](https://revolutiondeux.blogspot.com/2012/06/diamond-compressor.html)) | OP275 and LM358 op-amps, MPSA18, 2N5088 and 2N4401, a VTL5C3 vactrol |

- The three drawings agree on the audio path and the detector. None is Diamond's own, and they may go back to one
  trace. madbean's has 2N3904s throughout. The compact pedals of 2023 are other circuits (Aion FX).
- Circuit: a buffer (Q1), 100k against the vactrol's cell to ground, an op-amp of gain 3 to 33
  (COMPRESSION), the detector, a tilt EQ, the volume pot (100k audio). The detector: two op-amps
  give the signal and its inverse, each through 10n to a transistor's base (Q5, Q6). A peak beyond
  about 0.6 V turns one on, which pulls C20 (2.2u) down, and that lights the LED through 3.32k.
- COMPRESSION is the gain ahead of a fixed threshold: it lifts quiet notes and holds loud ones.
- The LED gets 2.2 mA at most, where the cell is about 20k: some 15 dB of reduction, and no more.
- Times, a step from -40 to -10 dBV and back, to within 1 dB, at Compression 6: attack 14 ms, release
  79 ms. The release is the cell's: C20 charges again through R24 in 7 ms.
- The VTL5C3 (PerkinElmer's data sheet; `VactrolCell`, `core/dsp/Optics.h`), its typical curves read
  off the drawings: resistance against current and turn-on and turn-off at 10 and 40 mA. Charge
  traps in the cell make the slow tail, 100k to 1M in 80 ms, that the release needs: with them the
  turn-offs are within x1.13 rms, without them x1.7. The settled resistance is within x1.4 from 0.3
  to 40 mA; the turn-ons within x1.5, faster than the sheet's below 1 ms. The curves start at 10 mA
  where the pedal ends at 2.2, and the sheet warns that parts spread most at 1 mA and below.
- The EQ (the Quad 34's tilt) pivots about 900 Hz and is flat in the middle. It inverts the
  signal, as the pedal does.
- Left out: the Quartz's own additions (the frequency and defeat switches, the hi-cut), the 820p
  across each coupling capacitor, the LED that shows the compression, the supply's diode and
  filter. In the engine, not in the SPICE reference: the EQ's buffer is a gain of 1, and the input
  buffer's bias diodes are a resistor.
- Guts: the cell's resistance at 1 mA, C20, R24 and C6 (the low end).
- Validation (`plugins/complab/reference/out/diamond/validation.txt`): within 0.44 % RMS over a whole run,
  the level within 0.02 dB over any 10 ms.
- Not yet checked against a real unit.

## SpringLab: the pans

A spring reverb is two things: a circuit that pushes current through a coil and amplifies what a
second coil returns, and the pan between them. The circuits are models like every other lab's.
The pan is not a circuit; this is what it is built from.

| id | TANK | Based on | Springs: delay, highest frequency | Decay |
|---|---|---|---|---|
| `2short` | 2 SHORT | Olson X-82, "very similar to the Accutronics Type 1" | 16.8 ms to 2300 Hz, 20.8 ms to 1950 Hz | 2.8 s |
| `2long` | 2 LONG | Accutronics type 4 (4AB3C1B, the Fender units' pan) | 34 and 41 ms to 4300 Hz | 3.4 s |
| `3short` | 3 SHORT | The pan of a Leem Pro KA-1210, "similar to the Type 8" | 22.1 ms to 3400 Hz, 23.4 ms to 4100 Hz, 27.8 ms to 3950 Hz | 2.7 s |
| `3long` | 3 LONG | Accutronics type 9 | 33, 37 and 41 ms to 4300 Hz | 3.4 s |

- A spring: its turns bend in their own plane as a wave runs along the wire (the curved-rod model
  of Fletcher, Tarnopolskaya and de Hoog, as J. Parker and S. Bilbao use it: "Spring
  reverberation: a physical perspective", DAFx-09). Low notes travel fastest and nothing above the
  transition frequency arrives, so two numbers give all of a spring: a low note's time from end to
  end, and the transition frequency. Between its ends it rings at every frequency that fits: the
  model is the sum of those modes, a few thousand decaying sines a pan, and every echo with its
  chirp comes out of that sum.
- The long pans: the maker's data give the delays and the decay (code 3, long: 2.75 to 4 s). The
  transition frequency (4.3 kHz) and the treble's loss, which grows with the square of the
  frequency, are what M. van Walstijn measured on a spring of a type 9 pan ("Numerical calculation
  of modal spring reverb parameters", DAFx2020).
- The short pans: the two whose impulse responses Parker and Bilbao published, each spring alone.
  Read from those: half the time between a spring's echoes, where its spectrum ends, and the
  decay of its bands.
- The coils are parts of the circuit: 8 ohm at 1 kHz in (coil A: 0.81 ohm DC, the rest
  inductance) and 2250 ohm out (coil B), from Accutronics' chart. So the driver sees the coil's
  inductance, which is why a tube driver's current falls with frequency.
- The core saturates: every input coil is rated at 3.5 ampere-turns RMS, and with ten times that
  "you will be lucky to get even twice the output" (R. Elliott, "Care and Feeding of Spring Reverb
  Tanks", who measured it). A tanh does that. The display's PAN row is the drive against that
  rating.
- How much comes back has no published figure: it is set so that the 6G15 returns what Fender's
  service drawing of the reissue prints, 6 mV at the pan's output with 50 mV in and the knobs half
  up (the model: 5.7 mV, averaged over tones around 1 kHz). One point, of one unit.
- CRASH kicks every mode at once, as a bump does.
- Not in it: the springs' own noise and microphony, two pans of one type differing, the way a
  spring's ends reflect differently with age. No long pan was measured for it: the 2 LONG and
  3 LONG are the maker's figures with one measured spring's treble.

## SpringLab: Fender Reverb Unit 6G15

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `reverb6g15` | Surf 61 | Fender Reverb Unit 6G15 (1961) | Fender's schematic and layout of the 6G15, read against each other; the service drawing of the reissue for the test levels | 12AT7, 6K6GT, 7025 (12AX7), a transformer |

- Circuit: the 12AT7 amplifies the guitar twice, DWELL between its halves; the 6K6GT drives the
  pan through a transformer; half the 7025 recovers the springs' few millivolts, which TONE and
  250 pF thin out; the other half, a cathode follower, carries the dry guitar; MIXER is a pot
  between the two.
- The tubes are Norman Koren's models ("Improved vacuum tube models for SPICE simulations", 1996)
  with the grid's conduction. He published no 6K6GT: that set is fitted to the data sheet's class A
  points (RCA, Tung-Sol), which it gives within 1 mA.
- The transformer (Fender 125A12A) has no data sheet: 30.15 turns to 1 as measured on an original,
  and the resistances and inductances of its replacement, Hammond's 1750AX (6.0 H, 345 ohm,
  423 mH of leakage). An estimate, and two Guts rows for that reason.
- DC voltages, Fender's (which it gives to 20 %) and the model's: first stage's plate 105 and
  119 V, second 120 and 125 V, 6K6GT cathode 24 and 25.8 V, its plate 285 and 287 V, recovery
  plate 160 and 170 V, the triodes' supply 250 and 250 V.
- What it does: 50 mV at 1 kHz with the knobs half up puts 86 mA into the pan, three times its
  rating: the unit drives its springs into saturation at ordinary levels, which is its sound.
- Left out: the power supply (the rectifier and its sag; the supply is a fixed 295 V), hum,
  the tubes' noise and microphony, the footswitch jack.
- Guts: the transformer's leakage and primary inductance, the driver's coupling capacitor (how
  much bass reaches the springs), the capacitor after the recovery stage.
- Validation (`plugins/springlab/reference/out/reverb6g15/validation.txt`): the circuit alone
  with the pan's coils, 13 cases from 10 mV to clipping: the output within 1.3 % RMS of SPICE and
  the current into the pan within 0.02 %, except at 5 kHz (0.2 % and 3.1 %).
- Not yet checked against a recording of a real unit.

## SpringLab: Fender Princeton Reverb, its reverb

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `princeton` | Black 64 | The reverb of a Fender Princeton Reverb AA1164 (1964) | Fender's schematic and layout of the AA1164, read against each other and against the AB763 drawings of the Deluxe and Twin Reverb, which share the reverb's values but the cathodes'; the reissue's service drawing for the test voltages | a 12AT7, one and a half 12AX7, a transformer |

- Circuit: the amp from its second stage on. That triode feeds the dry signal on through 3.3M
  and the springs through 500 pF and a 12AT7, both halves in parallel, into a transformer; half a
  12AX7 recovers them, REVERB sets how much joins the dry signal, and the other half amplifies the
  two together. Before it the amp has its first stage, tone controls and volume; after it the
  phase inverter and the power amp: none of those is in the model, which ends at line level,
  trimmed to the guitar's loudness.
- There is no dwell and no tone: how hard the springs are driven follows the level into the unit
  (DRIVE), as it follows the amp's volume. The 500 pF keeps the bass out of them.
- The transformer (Fender 125A20B): 54.7 turns to 1 from the voltages the reissue's service
  drawing prints across it unloaded (93 V, 1.7 V), and the resistances and inductances of its
  replacement, Hammond's 1750A (31 H, 1065 ohm, 1.54 H of leakage). An estimate.
- DC voltages, Fender's and the model's: second stage's plate 160 and 163.5 V, 12AT7 plates 400
  and 396 V, its cathodes 8.0 and 7.5 V, recovery plate 160 and 163.5 V, last stage's plate 160
  and 165 V.
- The triodes' supply (240 V) is a fixed fraction of the 400 V: the amp's filter capacitors hold
  it. The last stage's cathode stands on the 47 ohm that takes the power amp's feedback in the
  amp; here it only goes to ground.
- Guts: the transformer's leakage, the 500 pF, the capacitor after the recovery stage, the 3.3M of
  the dry path.
- Validation (`plugins/springlab/reference/out/princeton/validation.txt`): 12 cases: within
  0.25 % RMS of SPICE, except far into clipping (2.6 %) and at 5 kHz (0.9 % in the pan's current).
- Not yet checked against a recording of a real amp.

## EchoLab: the bucket-brigade chip and its compander

The DM-2 and the Memory Man delay the sound with Matsushita's MN3005: 4096 capacitors in a row, half of them holding
samples, handed on at every tick of a clock. The delay is 2048 clock periods. The circuits round it
are models like every other lab's; this is what the chip is built from.

- Its data sheet gives curves, and `core/dsp/Bbd.h` follows them at 15 V (`echotool chip`):
  distortion at 1 kHz 0.16, 0.35 and 0.65 % at 0.45, 1 and 1.6 V RMS (the sheet: 0.18, 0.31, 0.65),
  1.7 % at 1.85 V (2.5); at a 10 kHz clock -1.1 dB at 2.1 kHz and -2.1 at 3 kHz (-1.2, -2.2); at
  40 kHz -1.7 dB at 10 kHz (-1.9). On a lower supply its range shrinks as the sheet's curves do: 2.7 V
  either way at 15 V, 1.1 V on the DM-2's 8.7 V.
- It dulls the treble twice: by holding each sample for a whole period, and by the charge every
  transfer leaves behind, 3.4 % of a sample in each neighbour here, fitted to those responses.
- Its gain: the sheet says 0 dB, give or take 4. That spread matters more than any other number in
  these pedals: see the DM-2.
- The compander (NE570, NE571) is onsemi's data sheet: the rectifier's 10k, the gain cell's and the
  input's 20k, the 1.8 V reference, a gain of one at 0.775 V. Its averaging capacitor sets the
  attack and the release, 2.2 ms in the DM-2 and 10 ms in the Memory Man.
- Not in it: the chip's hiss and its clock's feedthrough (the pedals' balance trimmers are taken as
  set), leakage at the slowest clocks, the gain cell's own 0.3 % distortion.

## EchoLab: Boss DM-2

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `dm2` | Dark 81 | Boss DM-2 (1981) | The schematic in [Aion FX's documentation of its Amethyst](https://aionfx.com/project/amethyst-analog-delay/), a DM-2 with nothing changed in the audio path; onsemi's and Matsushita's data sheets | MN3005, MN3101, NE571, 4558, four transistors |

- Circuit: a buffer; an op-amp that lifts the treble; the compressor; a steep filter at about 3 kHz;
  the chip; two more filters; the expander. INTENSITY sends the repeats back into the compressor's
  summing node, ECHO into the last op-amp, which adds the dry sound and takes the lift back out. So
  ECHO never touches the dry sound.
- INTENSITY is linear as in the pedal. Aion's build has a log pot there.
- The clock: no data sheet of the MN3101 that gives a formula was found. The model is a CMOS
  oscillator's, 4.4 R C a period plus 2.1 us in the chip, which gives the pedal's 20 ms at one end; the
  CLOCK trimmer at 477k gives 300 ms at the other, at the 6.8 kHz Aion says to set.
- TIME turns the other way from the pedal's REPEAT RATE: up is longer, as on the other models.
- The chip's gain is 2 dB above the data sheet's typical, an estimate. At the typical one the first
  repeat is 4 dB under the note and the pedal takes off only from 9; Aion says it does at 12 o'clock,
  for which the chip would need the sheet's whole 4 dB. With 2 dB the first repeat is as loud as the
  note (ECHO up) and it takes off at about 7, first at 1.2 kHz, where the filters peak. A Guts row for that reason.
- Left out: the electronic bypass (EchoLab's own is clean), the supply's ripple.
- Guts: the chip's bias and gain, the CLOCK trimmer, R27 (the feedback), the compander's capacitors.
- Validation (`plugins/echolab/reference/out/dm2/validation.txt`): everything but the chip, 12 cases
  from 10 mV to clipping: the output within 0.2 % RMS of SPICE, 1.1 % at 2.5 kHz.
- Not yet checked against a recording of a real pedal.

## EchoLab: Electro-Harmonix Deluxe Memory Man

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `memoryman` | Warble 78 | Electro-Harmonix Deluxe Memory Man EH-7850 (1978) | New Sensor's [factory drawing](https://music-electronics-forum.com/filedata/fetch?id=985053) of the reissue on the same chips (9 July 1995, Howard Davis, who designed the original); his [calibration sheet of 1978](https://sites.google.com/site/davidmorrinoldsite/home/trouble/troubleeffects/electro-harmonix-memory-man/eh-7850-calibration); madbean's traces, [Skoolie](https://www.madbeanpedals.com/projects/_folders/Delay/pdf/Skoolie24.pdf) and Total Recall | two MN3005s, CD4047, NE570, ten op-amps |

- Circuit: LEVEL is the gain of the first op-amp, up to 20 dB, which the dry sound goes through too.
  The second adds the repeats and lifts the treble; the compressor; a filter; the first chip; an
  op-amp that makes up its loss; the second chip; two more filters; the expander. BLEND is a pot
  between the dry sound and the repeats.
- The factory drawing has R25 on the wrong side of R26: the model has it as traced from the board,
  which is what gives the gain of one the trimmer there is set for.
- Its trimmers are set by the calibration sheet, whose other figures the model then gives without
  being fitted to them: at the first chip's input flat to 900 Hz, a peak of 1.28 times at 2.5 kHz
  (the sheet: 1.33) and back at the start at 3.8 kHz; the LFO at 0.955 Hz for chorus and 4.36 Hz for
  vibrato (just under 1, about 4). GAIN 2 is set as madbean says, for the repeats to take off
  at three quarters of FEEDBACK.
- The clock's period is the calibration sheet's, 9 us with DELAY down and 130 us with it up: 37 to
  532 ms. Not derived: a varactor network lets the LFO bend the clock, and solved in ngspice as
  drawn it gives twice that at the long end. Its shape is from there: 5.5 % for each volt of the LFO,
  which is the sheet's swing of about 10 % at full DEPTH.
- DC voltages, measured on a build of madbean's Total Recall and the model's: the chips' outputs
  -10.1 and -9.7 V against -9.7 for both, the NE570's -4.71 and -6.76 V against -4.84 and -6.85.
- Left out: the overload lamp, the supplies' ripple.
- Guts: the four trimmers, the clock's C43, the compander's capacitors.
- Validation (`plugins/echolab/reference/out/memoryman/validation.txt`): everything but the chips
  and their clock, 13 cases: the output within 0.1 % RMS of SPICE, 1.2 % at 3 kHz and 0.6 % hard into
  clipping; the LFO's rate within 0.2 %.
- Not yet checked against a recording of a real pedal.

## EchoLab: Maestro Echoplex EP-3

| id | Menu name | Based on | Source | Parts |
|---|---|---|---|---|
| `echoplex` | Tape 70 | Maestro Echoplex EP-3 (1970) | Norlin's [Echoplex Owner-Service Manual](https://archive.org/details/maestro_ECHOPLEX_OWNER-SERVICE_MANUAL) with its supplement; the [drawing for serial no. 12961 to 28591](https://music-electronics-forum.com/filedata/fetch?id=912886); Nortronics' [head specifications](https://bh.hallikainen.org/uploads/harold/Nortronics7079L.pdf) | a tape loop, two heads, a JFET, four transistors |

- Circuit: a JFET amplifies the guitar and lifts its treble. From there it goes to ECHO VOLUME and
  through RECORD LEVEL, a trimmer, to two transistors, which drive the record head through an LC
  network. Two more amplify the play head's millivolts by about 60 dB; ECHO SUSTAIN sends part of that
  back to the recording. ECHO VOLUME is one pot with its wiper on ground, which shorts the echo at
  one end and the guitar at the other. The JFET stage is the "EP-3 preamp" sold as a pedal.
- Two corrections to the drawing. The supplement's: 0.022 uF belongs across the JFET's source
  resistor. And ours: the drawing has 0.002 uF round the whole RECORD LEVEL trimmer. So wired, the
  trimmer could not bring the echo down to where the manual has it set, by 14 dB, and the echo would
  have no bass. In the model it goes round the trimmer's 47k alone. An assumption: no traced board was
  found.
- GAIN is that trimmer. At 5 it stands as the manual says to set it: at 1 kHz and -20 dB the echo alone
  is as loud as the guitar alone (the model: within 1 dB).
- ECHO SUSTAIN is the parts list's 500K audio pot. The model takes off just above 8; the manual has a
  machine in order hold its echo at 6 to 8.
- DC voltages, the drawing's (which it gives to 20 %) and the model's: Q1's collector 3 and 3.5 V,
  Q2's 15 and 13.3, Q5's drain 14.4 and 13.8, Q3's collector 12.2 and 12.2, Q4's 14.3 and 14.3. The
  transistors have no published SPICE cards: the TIS98s' current gain (165) and the TIS58's pinch-off
  (-1.55 V) are what those voltages need.
- The tape and heads: Nortronics gives the current into this record head, the voltage out of this play
  head, what is left at 10 kHz and how far that is under the tape's limit, at 7.5 ips on 3M 190 tape.
  The model (`echotool tape`): 3.4 mV for 75 uA (3.4), -3 dB (-3), 12 dB (12). Its losses are
  Wallace's formulas (1951); its curve is Langevin's, what a biased tape follows. The tape's distance
  to the head is the one number fitted, so it stands for the recording's own losses too.
- Its speed, 8 ips, and the 60 to 600 ms are published measurements of a real one ([Arnardottir, Abel
  and Smith, 2008](https://aes.org/publications/elibrary/elibrary-page/?id=14800); Zoelzer's DAFX).
- DEPTH is not on the machine: it is how unevenly the transport runs. 5 is the manual's limit, 0.3 %
  RMS. How that is shared out is an estimate: most at the pressure roller's 3.5 Hz, less at the capstan's 22
  Hz, [what stands out in one real machine](https://github.com/DingJR/Echoplex), and a slow wander.
- Left out: the bias oscillator and what leaks of it, the hysteresis that is left with a bias,
  the erase head (the tape comes round clean), the splice, dropouts, hiss, sound-on-sound.
- Guts: the JFET's pinch-off, the tape's speed, its distance to the head, its headroom.
- Validation (`plugins/echolab/reference/out/echoplex/validation.txt`): everything but the tape, 13 cases
  from 10 mV to 1.5 V: the output within 0.1 % RMS of SPICE, 0.3 % with the repeats at their loudest, 0.6
  % at 5 kHz.
- Not yet checked against a recording of a real machine.
