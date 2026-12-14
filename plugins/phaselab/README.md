# PhaseLab

Phasers, and an optical tremolo, as a free plugin, each one a simulation of the real circuit,
its LFO included, checked against SPICE. Part of [PedalLab](../../README.md).

**In development.** The Phase 90, the Phase 45, the Uni-Vibe, the Small Stone and the Demeter
Tremulator are in. Each model is checked against SPICE; how close each sounds to the real
pedal is still being checked by ear.

## The phasers

| Model | Based on | Status |
|---|---|---|
| Phase 90 | MXR Phase 90: Script (1974) and Block logo, on the Mode switch | Validated against SPICE, audio path and LFO |
| Phase 45 | MXR Phase 45 (1976): two stages, one notch, a gentler sweep; no switch | Validated against SPICE, audio path and LFO |
| Uni-Vibe | Shin-ei Uni-Vibe (1968): four stages swept by a lamp and four LDRs, Chorus and Vibrato on the Mode switch | Validated against SPICE, audio path, LFO and lamp; its LDRs fitted to measurements of an original |
| Small Stone | Electro-Harmonix Small Stone, Issue J: four OTA stages, Color on the Mode switch | Validated against SPICE, audio path and LFO |
| Tremulator | Demeter TRM-1 Tremulator: an optical tremolo, its LED lighting a vactrol's cell; no switch | Validated against SPICE, audio path, LFO and LED; the vactrol fitted to its data sheet |

## Controls

- **Speed**: the pedal's own knob (the Small Stone's Rate). The display's SWEEP row shows
  where the sweep is (on the Tremulator, how far the level dips) and its rate in Hz, measured
  from the circuit's own LFO, which is not a clean triangle: there is no tempo sync, as on the
  real pedal.
- **Depth**: on models that have one: the Uni-Vibe's Intensity, how much of its LFO swings the
  lamp, and the Tremulator's Depth, how far the level dips. The Phase 90, the Phase 45 and the
  Small Stone have none: it does nothing there.
- **Mode**: the model's switch, its positions named beside it. On the Phase 90, Script is the
  1974 circuit and Block adds the later version's feedback resistor, which makes the sweep
  resonate. On the Uni-Vibe, Chorus mixes the shifted signal with the dry one (the notches),
  Vibrato plays it alone (the pitch wobble). On the Small Stone, Color feeds the output back
  to the input, which peaks the sound between the notches, and widens and slows the sweep.
  The Phase 45 and the Tremulator have none.
- **Source**: what plays into the pedal (a passive single coil or humbucker, or a buffer).
- **Drive**: how hard the recording hits the pedal, in volts at full scale (0 dB = 1 V).
- **Output**: level after the pedal. **Quality**: the circuit at 88-96 or 176-192 kHz. Normal
  is the default: a phaser hardly clips, and its circuit is the labs' biggest.
- **Phase on**: the footswitch. Bypassed, the LFO keeps running, as the real pedal's does.
- **Guts** (the gear): the current model's part values, for dialing it in by ear: the trimmer
  that sets where the sweep sits, the JFETs (pinch-off, Idss, how well matched), and per
  model the Phase 90's mixer transistor and Block resistor, the Phase 45's bias line, the
  Uni-Vibe's lamp, LDRs and speed range, the Small Stone's OTAs, sweep range, LFO timing
  and Color feedback, the Tremulator's LED trimmer, vactrol and LFO timing. It shows the bias
  voltages they give, and saves them with the project.

The research is in [docs/models.md](../../docs/models.md#phaselab-phase-90), the validation in
[docs/development.md](../../docs/development.md#phaselab).
