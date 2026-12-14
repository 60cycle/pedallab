"""The wah models against measurements of real pedals (other than the GCB-95: fit_gcb95.py).

Source: Helmholtz's bench measurements in the music-electronics-forum.com thread "A 'Vox-Wah'
project, some circuit analysis and measuring results" (923600, 2021). Each figure is an
analyzer plot (0.1 Vrms in, linear volts against log frequency, 100 Hz..30 kHz); the numbers
below were extracted from the plots' pixels (each curve has its own colour), to about 1 %
in frequency and 0.3 dB in level. Figures (https://music-electronics-forum.com/filedata/fetch?id=...):

    931645  Vox V847, heel with R2 = 1.5k (stock) and 2.2k, and toe
    925861  Sola Sound (Colorsound) wah, stock ("no Re"), heel and toe
    927066  Sola Sound wah, 1977, original, six treadle positions (a later variant:
            470k input resistor, 100k across the pot)

Helmholtz notes that the Sola wah already distorts at 0.1 Vrms in, which lowers its measured
peaks and Q. Pedal positions are the ends of the treadle's travel.

Checks each model's pedal mapping (dsp/models/*.cpp, copied below) in SPICE at heel and toe,
and the V847's R2 change. Writes out/measured.txt.

    uv run reference/measured.py
"""

from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

import numpy as np

from run_sweep import NGSPICE, OUT, SPICE, metrics, netlist
from wahs import LINE, WAHS

# pedal -> (peak Hz, peak dB at 0.1 Vrms in, Q), measured
MEASURED = {
    "v847": {"heel": (488, 17.6, 7.9), "toe": (2196, 18.7, 2.5)},
    "colorsound": {"heel": (324, 25.0, 7.1), "toe": (2221, 27.8, 2.2)},
}
SOLA_1977 = [(299, 18.8), (342, 19.3), (435, 14.9), (488, 13.3), (592, 10.7), (1959, 4.0)]  # Hz, Q
V847_R2_BOOST_DB = 19.0 - 17.6  # heel peak with R2 = 2.2k instead of 1.5k

# WahModel taper and travel: taperBase, heelRotation, toeRotation
MAPPING = {"v847": (16.0, 0.928, 0.005), "colorsound": (148.413, 0.787, 0.028)}


def pedal_to_pot(model: str, pedal: float) -> float:
    b, heel, toe = MAPPING[model]
    r = heel + (toe - heel) * pedal
    return (b**r - 1) / (b - 1)


def response(model: str, pot: float, edit: tuple[str, str] | None = None) -> tuple[np.ndarray, np.ndarray]:
    wah = WAHS[model]
    with tempfile.TemporaryDirectory() as tmp:
        data, cir = Path(tmp) / "ac.txt", Path(tmp) / "wah.cir"
        text = netlist(wah, pot, LINE, False, analysis="ac dec 400 20 20k\nwrdata {out} v(out)")
        if edit:  # a changed copy of the model's subcircuit
            lib = (SPICE / wah.lib).read_text()
            assert lib.count(edit[0]) == 1, edit[0]
            (Path(tmp) / wah.lib).write_text(lib.replace(*edit))
            text = text.replace(str(SPICE / wah.lib), str(Path(tmp) / wah.lib))
        cir.write_text(text.replace("{out}", str(data)))
        subprocess.run([NGSPICE, "-b", str(cir)], check=True, capture_output=True)
        f, re, im = np.loadtxt(data, usecols=(0, 1, 2), unpack=True)
    # 0.1 Vrms in: the AC gain is the level the analyzer shows, relative to the input
    return f, 20 * np.log10(np.hypot(re, im))


def main() -> None:
    lines = ["Wah models against measurements of real pedals (reference/measured.py)", "",
             f"{'model':<12}{'pedal':<6}{'pot t':>8}{'peak Hz':>9}{'meas.':>7}{'error':>8}"
             f"{'Q':>6}{'meas.':>6}{'dB':>7}{'meas.':>7}"]
    for model, points in MEASURED.items():
        for pedal_name, (hz, db, q) in points.items():
            t = pedal_to_pot(model, 0.0 if pedal_name == "heel" else 1.0)
            fp, gp, qp = metrics(*response(model, t))
            lines.append(f"{model:<12}{pedal_name:<6}{t:>8.4f}{fp:>9.0f}{hz:>7}{1200 * np.log2(fp / hz):>+7.0f}c"
                         f"{qp:>6.1f}{q:>6.1f}{gp:>+7.1f}{db:>+7.1f}")
    lines.append("")
    t = pedal_to_pot("v847", 0.0)
    base = metrics(*response("v847", t))[1]
    mod = metrics(*response("v847", t, ("R2   b1   na   1.5k", "R2   b1   na   2.2k")))[1]
    lines.append(f"V847, R2 1.5k -> 2.2k at the heel: peak {mod - base:+.1f} dB (measured {V847_R2_BOOST_DB:+.1f} dB)")
    lines.append("")
    lines.append("Sola Sound 1977 (a later Colorsound variant, not the model's circuit), six treadle positions:")
    lines.append("   " + ", ".join(f"{hz} Hz Q {q}" for hz, q in SOLA_1977))
    lines.append("The Colorsound's toe is set by L1 and C7 alone (the 1977 variant's changes don't touch")
    lines.append(f"them): two units, {SOLA_1977[-1][0]} and {MEASURED['colorsound']['toe'][0]} Hz, geometric mean "
                 f"{(SOLA_1977[-1][0] * MEASURED['colorsound']['toe'][0]) ** 0.5:.0f} Hz.")
    text = "\n".join(lines) + "\n"
    (OUT / "measured.txt").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
