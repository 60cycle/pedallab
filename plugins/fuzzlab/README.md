# FuzzLab

Fuzz pedals as a free plugin, each one a simulation of the real circuit, checked against
SPICE. Part of [PedalLab](../../README.md).

**In development.** In the download from the next release. Each model is checked against SPICE; how close each sounds to the real pedal is still being checked by ear.

## The fuzzes

| Model | Based on | Status |
|---|---|---|
| Si Face | Fuzz Face, silicon (two BC108C/BC109C-type NPNs) | Validated against SPICE |
| Ge Face | Fuzz Face, germanium (1966-69, two NKT275 PNPs) | Validated against SPICE. No NKT275 model exists: its transistors are a measured OC44's, set to the gain and leakage of a selected pair |
| Range 66 | Rangemaster treble booster (1966, one OC44) | Validated against SPICE, with a measured OC44. One knob: Boost (on VOLUME); FUZZ is taped over |
| Bender II | Tone Bender MkII (1966, three OC75s) | Validated against SPICE. The OC75 model is fitted to an original unit's voltages |
| Muff 77 | Big Muff Pi V3 (red/black, about 1977) | Validated against SPICE |
| Octavia | Octavia (Tycobrahe, 1973-76, a copy of a 1968-69 Roger Mayer unit) | Validated against SPICE. The original's transformer is unidentified: this is the Xicon part the reissue uses, at the inductance builders measured |

## Controls

- **Volume, Fuzz**: the pedal's own knobs. Each model shows its own names (Level and Attack on
  the Tone Bender, Sustain on the Big Muff, Boost on the Octavia). The Big Muff's Tone is on the
  display: drag it. The Rangemaster has only Boost.
- **Guitar volume**: the volume knob on a passive guitar, in front of the pedal. A fuzz's low
  input impedance pulls on it, which is how a Fuzz Face cleans up when you turn the guitar
  down. With Source on Buffered/line the knob is taped over. A buffer in front stops the
  cleanup, as it does with the real pedal.
- **Source**: what plays into the pedal (a passive single coil or humbucker, or a buffer).
- **Drive**: how hard the recording hits the pedal, in volts at full scale (0 dB = 1 V).
- **Output**: level after the pedal. **Quality**: the circuit at 88-96 or 176-192 kHz.
- **Fuzz on**: the footswitch.
- **Guts** (the gear): the current model's part values, for dialing it in by ear:
  transistor gain, leakage and speed, and the resistors builders select on test. It shows the
  bias voltages they give, and saves them with the project.

The research and the validation are in [docs/development.md](../../docs/development.md#fuzzlab).
