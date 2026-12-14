"""The phaser models that have a SPICE reference: the Python side of dsp/models/.

Each model is two subcircuits in spice/<lib>:

    .subckt <id> in out vcc <controls> params: Mode=<0|1>   (Mode does nothing without a switch)
    .subckt <id>_lfo <controls> vcc kick params: Speed=<t> ...

the audio path, its control nodes (the Phase 90's JFET gates) as pins, and the LFO that drives
them. Speed is the SPEED pot's position t (core/dsp/Pot.h), the C++ model's knob 0. The id is
the same as the C++ model's id (phasetool models).
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Phaser:
    id: str  # subcircuit name, C++ model id, and folder name in out/
    name: str
    lib: str  # file in spice/
    controls: tuple[str, ...]  # the audio subcircuit's control pins, in the C++ model's order
    speed_taper: float  # the SPEED pot's taper base (core/dsp/Pot.h)
    modes: int = 2  # the Mode switch's positions (1: no switch)
    vcc: float = 9.0


PHASERS = {p.id: p for p in [
    Phaser("phase90", "MXR Phase 90", "phase90.lib", ("gate",), speed_taper=1 / 81),
    Phaser("phase45", "MXR Phase 45", "phase45.lib", ("gate",), speed_taper=1 / 81, modes=1),
]}


def taper(r: float, base: float) -> float:
    """Knob rotation to pot position, as core/dsp/Pot.h."""
    return r if base == 1 else (base ** r - 1) / (base - 1)
