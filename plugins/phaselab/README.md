# PhaseLab

Phasers as a free plugin, each one a simulation of the real circuit, its LFO included, checked
against SPICE. Part of [PedalLab](../../README.md).

**In development.** The Phase 90 and the Phase 45 are in; the Uni-Vibe, Small Stone and
Demeter Tremulator come next. Each model is checked against SPICE; how close each sounds to
the real pedal is still being checked by ear.

## The phasers

| Model | Based on | Status |
|---|---|---|
| Phase 90 | MXR Phase 90: Script (1974) and Block logo, on the Mode switch | Validated against SPICE, audio path and LFO |
| Phase 45 | MXR Phase 45 (1976): two stages, one notch, a gentler sweep; no switch | Validated against SPICE, audio path and LFO |

## Controls

- **Speed**: the pedal's own knob. The display's SWEEP row shows where the sweep is and its
  rate in Hz, measured from the circuit's own LFO, which is not a clean triangle: there is no
  tempo sync, as on the real pedal.
- **Depth**: on models that have one. The Phase 90 and the Phase 45 have none: it does
  nothing there.
- **Mode**: the model's switch, its positions named beside it. On the Phase 90, Script is the
  1974 circuit and Block adds the later version's feedback resistor, which makes the sweep
  resonate. The Phase 45 has none.
- **Source**: what plays into the pedal (a passive single coil or humbucker, or a buffer).
- **Drive**: how hard the recording hits the pedal, in volts at full scale (0 dB = 1 V).
- **Output**: level after the pedal. **Quality**: the circuit at 88-96 or 176-192 kHz. Normal
  is the default: a phaser hardly clips, and its circuit is the labs' biggest.
- **Phase on**: the footswitch. Bypassed, the LFO keeps running, as the real pedal's does.
- **Guts** (the gear): the current model's part values, for dialing it in by ear: the trimmer
  that sets where the sweep sits, the JFETs (pinch-off, Idss, how well matched), and per
  model the Phase 90's mixer transistor and Block resistor, the Phase 45's bias line. It
  shows the bias voltages they give, and saves them with the project.

The research and the validation are in [docs/development.md](../../docs/development.md#phaselab).
