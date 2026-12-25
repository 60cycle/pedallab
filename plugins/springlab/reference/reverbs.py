"""The reverb models that have a SPICE reference: the Python side of dsp/models/.

Each model is a subcircuit in spice/ with the shared interface

    .subckt <id> in out vcc send ret params: <Knob>=<0..1> ...

whose parameters are its knobs' pot positions t (core/dsp/Pot.h), in the C++ model's knob
order; send and ret are the pan's plugs (its input coil from send to ground, its output coil from
ground to ret). The id is the same as the C++ model's id (springtool models).
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Coil:
    ohms: float
    henries: float


# plugins/springlab/dsp/Tank.cpp
INPUT_A = Coil(0.81, 1.27e-3)
OUTPUT_B = Coil(200.0, 0.357)


@dataclass(frozen=True)
class Reverb:
    id: str  # subcircuit name, C++ model id, and folder name in out/
    name: str
    libs: tuple[str, ...]  # files in spice/
    knobs: tuple[str, ...]  # the subcircuit's pot parameters, in the C++ model's knob order
    vcc: float
    input: Coil = INPUT_A
    output: Coil = OUTPUT_B


REVERBS = {r.id: r for r in [
    Reverb("reverb6g15", "Fender Reverb Unit 6G15", ("reverb6g15.lib",), ("Dwell", "Mixer", "Tone"), 295.0),
    Reverb("princeton", "Fender Princeton Reverb AA1164, its reverb", ("princeton.lib",), ("Reverb",), 400.0),
]}
