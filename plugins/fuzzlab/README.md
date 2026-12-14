# FuzzLab

Fuzz pedals as a free plugin, each one a simulation of the real circuit, checked against
SPICE. Part of [PedalLab](../../README.md).

**In development.** It builds and passes its tests. It is not in the release download yet:
it still has a plain editor and waits for its pedal art.

## The fuzzes

| Model | Based on | Status |
|---|---|---|
| Si Face | Fuzz Face, silicon (two BC108C/BC109C-type NPNs) | Validated against SPICE |
| Ge Face | Fuzz Face, germanium (PNP) | Planned: needs PNP and leakage in the simulator |
| Rangemaster | Dallas Rangemaster treble booster (germanium) | Planned: needs PNP and leakage |
| Bender | Tone Bender MkII | Planned |
| Muff | Big Muff Pi | Planned: needs diodes between two nodes |

## Controls

- **Volume, Fuzz, Tone**: the pedal's own knobs. Each model shows its own names; a Fuzz Face
  has no Tone.
- **Guitar volume**: the volume knob on a passive guitar, in front of the pedal. A fuzz's low
  input impedance pulls on it, which is how a Fuzz Face cleans up when you turn the guitar
  down. With Source on Buffered/line it does nothing: a buffer in front stops the cleanup, as
  it does with the real pedal.
- **Source**: what plays into the pedal (a passive single coil or humbucker, or a buffer).
- **Drive**: how hard the recording hits the pedal, in volts at full scale (0 dB = 1 V).
- **Output**: level after the pedal. **Quality**: the circuit at 88-96 or 176-192 kHz.
- **Fuzz on**: the footswitch.

The research and the validation are in [docs/development.md](../../docs/development.md#fuzzlab).
