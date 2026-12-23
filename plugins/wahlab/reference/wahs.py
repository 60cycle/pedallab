"""The wah models that have a SPICE reference: the Python side of dsp/models/.

Each model is a subcircuit in spice/<lib> with the shared interface

    .subckt <id> in out vcc params: Pot=<0..1>

where Pot is the pot position t of dsp/WahModel.h (the wiper-to-end-B resistance as a
fraction of the track). The id is the same as the C++ model's id (wahtool models).
"""

from __future__ import annotations

from dataclasses import dataclass

import numpy as np


@dataclass(frozen=True)
class Wah:
    id: str  # subcircuit name, C++ model id, and folder name in out/
    name: str
    lib: str  # file in spice/
    vcc: float = 9.0
    buffer: str | None = None  # subcircuit of an optional input buffer ("buffered" variant)
    hfe_param: str | None = None  # transistor-gain .param in transistors*.lib, for the sensitivity plot
    hfe_nominal: float = 0.0


WAHS = {
    w.id: w
    for w in [
        Wah("gcb95", "Dunlop GCB-95", "gcb95.lib", buffer="gcb95_inbuf", hfe_param="BF18", hfe_nominal=2365),
        Wah("v847", "Vox V847", "v847.lib", hfe_param="BF18", hfe_nominal=2365),
        Wah("colorsound", "Colorsound Wah", "colorsound.lib", hfe_param="BF109C", hfe_nominal=677),
        Wah("boomerang", "Maestro Boomerang", "boomerang.lib", hfe_param="BF368", hfe_nominal=187.6),
        Wah("badhorsie2", "Morley Bad Horsie 2", "badhorsie2.lib", hfe_param="BF3904", hfe_nominal=416.4),
        Wah("badhorsie2contour", "Morley Bad Horsie 2 Contour", "badhorsie2.lib", hfe_param="BF3904",
            hfe_nominal=416.4),
    ]
}

# Pot positions of every sweep: 16 log-spaced points from 1e-3 to 1 (also in wahtool
# and WahModel::peakHz).
POTS = np.geomspace(1e-3, 1.0, 16)

# Typical passive single-coil pickup plus about 3 m of cable, as seen from the jack
# (core/dsp/Source.cpp, Source::SingleCoil).
GUITAR = "Rpu src p1 6k\nLpu p1 in 2.5\nCpu in 0 400p"
LINE = "Rs src in 1"


def variants(wah: Wah) -> dict[str, tuple[str, bool]]:
    """name: (source network, whether the model's input buffer is in front)."""
    v = {"line": (LINE, False)}
    if wah.buffer:
        v["buffered"] = (LINE, True)
    v["guitar"] = (GUITAR, False)
    return v
