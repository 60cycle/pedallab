"""The compressor models that have a SPICE reference: the Python side of dsp/models/.

Each model is a subcircuit in spice/ with the shared interface

    .subckt <id> in out vcc params: <Knob>=<0..1> ...

whose parameters are its knobs' pot positions t (core/dsp/Pot.h), in the C++ model's knob
order. The id is the same as the C++ model's id (comptool models).
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Comp:
    id: str  # subcircuit name, C++ model id, and folder name in out/
    name: str
    libs: tuple[str, ...]  # files in spice/
    knobs: tuple[str, ...]  # the subcircuit's pot parameters, in the C++ model's knob order
    vcc: float = 9.0


COMPS = {c.id: c for c in [
    Comp("dynacomp", "MXR Dyna Comp", ("dynacomp.lib",), ("Out", "Sens")),
    Comp("ross", "Ross Compressor", ("dynacomp.lib", "ross.lib"), ("Out", "Sens")),
    Comp("squeezer", "Dan Armstrong Orange Squeezer", ("squeezer.lib",), ("Out",)),
    Comp("diamond", "Diamond Compressor", ("diamond.lib",), ("Vol", "Comp", "Eq")),
]}
