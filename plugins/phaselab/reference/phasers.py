"""The phaser models that have a SPICE reference: the Python side of dsp/models/.

Each model is subcircuits in spice/<lib>: the audio path and the LFO that sweeps it, which
meet in one of three ways. Control voltages (the Phase 90's JFET gates), pins of both:

    .subckt <id> in out vcc <controls> params: Mode=<0|1>   (Mode does nothing without a switch)
    .subckt <id>_lfo <controls> vcc kick params: Speed=<t> ...

or light (the Uni-Vibe): a lamp in the LFO, its filament's temperature on a pin (volts =
kelvin), and photocells (LDRs) in its light, each one's conductance on a pin (volts =
microsiemens), the audio path taking their resistances as parameters:

    .subckt <id> in out vcc params: Mode=<0|1> L1=<ohms> .. Ln=<ohms>
    .subckt <id>_lfo vcc kick lampk params: Speed=<t> Depth=<t> ...
    .subckt <id>_ldrs lampk g1 .. gn

(or an LED and a vactrol's cell, the Tremulator: lampk then the LED's current in mA, its source
still Vlamp; its DEPTH pot in the audio path, a parameter Depth=<t> there too)

or a bias current (the Small Stone): the LFO drives the audio path's OTAs' bias pins, tied
together on a pin `bus` of both (the pins' diodes in the audio subcircuit, and in a third for
the LFO alone to drive); the LFO takes the Mode switch too, which has a pole there:

    .subckt <id> in out vcc bus params: Mode=<0|1>
    .subckt <id>_lfo bus vcc kick params: Speed=<t> Mode=<0|1>
    .subckt <id>_pins bus

Speed and Depth are the knobs' pot positions t (core/dsp/Pot.h), the C++ model's knobs 0 and
1. The id is the same as the C++ model's id (phasetool models).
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
    lfo_vcc: float = 0.0  # the LFO's supply, if not vcc
    cells: int = 0  # photocells, lit by the LFO's lamp (no controls then)
    depth_taper: float = 1.0  # the DEPTH pot's taper base, if it has one
    bias: bool = False  # the LFO biases OTAs (no controls then)
    led: bool = False  # the cells are lit by an LED (a vactrol's), not a lamp
    audio_depth: float = -1.0  # DEPTH's rotation in the static checks, where the pot is in the audio path

    @property
    def lfo_supply(self) -> float:
        return self.lfo_vcc or self.vcc


PHASERS = {p.id: p for p in [
    Phaser("phase90", "MXR Phase 90", "phase90.lib", ("gate",), speed_taper=1 / 81),
    Phaser("phase45", "MXR Phase 45", "phase45.lib", ("gate",), speed_taper=1 / 81, modes=1),
    Phaser("univibe", "Shin-ei Uni-Vibe", "univibe.lib", (), speed_taper=1 / 81, vcc=17.0, lfo_vcc=21.0, cells=4),
    Phaser("smallstone", "EHX Small Stone", "smallstone.lib", (), speed_taper=1 / 81, bias=True),
    Phaser("tremulator", "Demeter Tremulator", "tremulator.lib", (), speed_taper=1.0, modes=1, cells=1, led=True,
           audio_depth=0.7),
]}


def taper(r: float, base: float) -> float:
    """Knob rotation to pot position, as core/dsp/Pot.h."""
    return r if base == 1 else (base ** r - 1) / (base - 1)
