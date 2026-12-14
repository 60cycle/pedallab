"""The fuzz models that have a SPICE reference: the Python side of dsp/models/.

Each model is a subcircuit in spice/<lib> with the shared interface

    .subckt <id> in out vcc params: <Knob>=<0..1> ...

whose parameters are its knobs' pot positions t (core/dsp/Pot.h), in the C++ model's knob
order. The id is the same as the C++ model's id (fuzztool models).
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Fuzz:
    id: str  # subcircuit name, C++ model id, and folder name in out/
    name: str
    lib: str  # file in spice/
    knobs: tuple[str, ...]  # the subcircuit's pot parameters, in the C++ model's knob order
    vcc: float = 9.0


FUZZES = {f.id: f for f in [
    Fuzz("fuzzface_si", "Fuzz Face (silicon)", "fuzzface_si.lib", ("Vol", "Fuzz")),
    Fuzz("fuzzface_ge", "Fuzz Face (germanium)", "fuzzface_ge.lib", ("Vol", "Fuzz"), vcc=-9.0),
    Fuzz("rangemaster", "Rangemaster", "rangemaster.lib", ("Boost",), vcc=-9.0),
    Fuzz("tonebender_mk2", "Tone Bender MkII", "tonebender_mk2.lib", ("Level", "Attack"), vcc=-9.0),
    Fuzz("bigmuff", "Big Muff Pi V3", "bigmuff.lib", ("Vol", "Sustain", "Tone")),
    Fuzz("octavia", "Octavia", "octavia.lib", ("Vol", "Boost"), vcc=-9.0),
]}

# Typical passive single-coil pickup (core/dsp/Source.cpp, Source::SingleCoil): the pickup,
# the guitar's volume pot (250k audio; GVOL is its position t) and the pickup's and about
# 3 m of cable's capacitance at the jack.
GUITAR = ("Rpu src p1 6k\nLpu p1 coil 2.5\n"
          "Rgva coil in {250k*(1-GVOL)+1}\nRgvb in 0 {250k*GVOL+1}\nCpu in 0 400p")
LINE = "Rs src in 1"
