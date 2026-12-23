# Collected wah circuits (third-party, unmodified)

Wah-pedal circuits found online as SPICE netlists or schematics that a SPICE
netlist can be made from. They are stored here exactly as downloaded, pinned to
the commit listed in `SOURCES.tsv`. The guitarix schematics are the source of the
models in `reference/spice/` and `dsp/models/` (all but the GCB-95, which comes from
the LTspice file); the rest are not used yet: see `TODO.md` at the repository root.

Found on 2026-12-12, mostly by searching GitHub.

## Pedals

| Pedal | File | Format | Inductor (DCR) | Pot | License |
|---|---|---|---|---|---|
| Dunlop Cry Baby GCB-95 | `guitarix-gschem/wahwah.sch` (+ `build-GC_B95.py`) | gEDA/gschem | 0.5 H (60 Ω) | 100k | GPL-2+ |
| Vox V847 | `guitarix-gschem/VoxWahV847.sch` | gEDA/gschem | 0.5 H (60 Ω) | 80k | GPL-2+ |
| Colorsound wah | `guitarix-gschem/ColorsoundWah.sch` | gEDA/gschem | 0.5 H (60 Ω) | 99k | GPL-2+ |
| Maestro Boomerang | `guitarix-gschem/MaestroBoomerang.sch` | gEDA/gschem | 0.5 H (60 Ω) | 25k | GPL-2+ |
| Vox V847 | `ildus-vox-v847/wahwah.sch` (+ `2sc2240.lib` BJT model) | KiCad 4 (EESchema) | 500 mH | 100k | none stated |
| Dunlop Cry Baby GCB-95 | `cushychicken-ltspice/dunlop-crybaby-wah.asc` | LTspice | 500 mH (ideal) | 100k | none stated |
| Dunlop Cry Baby GCB-95 | `livespice/Dunlop Cry Baby GCB-95.schx` | LiveSPICE | 500 mH | 100k | MIT |
| Cry Baby clone | `camilotejeiro-wah/wah_pedal.cir` (+ KiCad `.sch`/`.net`, Qucs `.sch`) | SPICE netlist (KiCad export) | 500 mH | 100k | MIT |
| DIY "WahWahWah" (switchable voicings) | `z2amiller-wahwahwah/fx-WahWahWah.kicad_sch` | KiCad 6+ | 500 mH | 100k | CERN-OHL-P |
| DIY fuzz-wah, wah section | `jorgelandiars-fuzzwah/wah.kicad_sch` | KiCad 6+ | "500uH" (probably 500 mH) | 50k | none stated |

The guitarix schematics are the richest source: four pedals drawn for guitarix's
DK simulator, with transistor parameters and the inductor's DC resistance on each
part. Their pot attribute (`value=100k,var=Wah,a=5`) gives the taper. They use
only stock gEDA symbols, so `lepton-netlist -g spice-sdb` (or gnetlist) should
turn them into SPICE netlists. The DCR values are a lead for the open point in
`docs/models.md` ("Open points") about inductor losses.

Files with no stated license (the LTspice GCB-95, the ildus V847 and the fuzz-wah) are
not in the repository: `.gitignore` keeps them out. `SOURCES.tsv` gives the repository,
commit and path of each, to download them for local reference.

## Leads not downloaded

- **Morley VAI-2 Bad Horsie 2** engineering print (schmvai2a.dwg, Rev A, 2001):
  https://schematicsonline.com/wp-content/uploads/2022/11/Morley_Tel-Ray-steve-vai-bad-horsie-2-contour-wah-model-vai-2.pdf
  (sha256 `ab288c9f…4f924`, full hash in `reference/spice/badhorsie2.lib`). Not stored
  here: the print forbids reproduction. It is the source of `badhorsie2.lib`.

- **Circuit Bench** (bench.swellamps.com): interactive models of wah-inductor-1967
  (Clyde McCoy, 660 mH, 100k damping), -1972, -1975, wah-inductor-tone-1970s,
  wah-swell-1970 (Colorsound), wah-formant-1970, wah-fuzz-1973/-1975,
  wah-opamp-1993, plus envelope filters. No SPICE export was found.
- **dataforte-audio/why-cry** (GitHub): `tools/gen_tf.py` holds component sets for
  Vox V847, Clyde McCoy 1967, GCB-95, Colorsound, a 535Q-style and a bass wah.
  Values only, not SPICE; useful as a cross-check.
- **ElectroSmash** GCB-95 and V847 analyses: schematics and part lists, no sim files.
- **R.G. Keen, "The Technology of Wah Pedals"** (geofex.com): value tables for many
  wahs; netlists would have to be written from it by hand.
- **All About Circuits** thread "Simulating the frequency response of a Vox wah
  pedal": its .asc is said to come from ltwiki.org; not found there.
