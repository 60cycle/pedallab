"""The echo models that have a SPICE reference: the Python side of dsp/models/.

Each model is a subcircuit in spice/ with the interface

    .subckt <id> in out <o1 ...> <c1 ...> params: <Knob>=<0..1> ...

whose parameters are its knobs' pot positions t (core/dsp/Pot.h), in the C++ model's knob
order; o1 and o2 are the bucket-brigade chips' outputs, c1 and c2 their input pins. It has its own
supplies. The id is the same as the C++ model's id (echotool models).

A tape in place of the chips: o1 is the play head's voltage, c1 what the record head's current makes on
its resistance.
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Echo:
    id: str  # subcircuit name, C++ model id, and folder name in out/
    name: str
    libs: tuple[str, ...]  # files in spice/
    knobs: tuple[str, ...]  # the subcircuit's pot parameters, in the C++ model's knob order
    chips: int
    chip_ohms: float = 5e3  # behind its output: the MN3005's followers (core/dsp/Bbd.h)
    lfo: float = 0.0  # its LFO's supply, <id>_lfo; 0: none


ECHOES = {e.id: e for e in [
    Echo("dm2", "Boss DM-2", ("compander.lib", "dm2.lib"), ("Rate", "Intensity", "Echo"), 1),
    Echo("memoryman", "Electro-Harmonix Deluxe Memory Man EH-7850", ("compander.lib", "memoryman.lib"),
         ("Delay", "Feedback", "Blend", "Level", "Depth"), 2, lfo=15.0),
    Echo("echoplex", "Maestro Echoplex EP-3", ("echoplex.lib",), ("Delay", "Sustain", "Volume", "Record", "Wow"), 1,
         chip_ohms=1.0),
]}
