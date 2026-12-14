"""Where the GCB-95's inductor losses and pedal taper come from: published measurements.

There is no real pedal to measure here, so two published data sets stand in for one:

1. CCRMA's measurement of a real Dunlop "Original CryBaby" GCB-95 (J. O. Smith,
   https://ccrma.stanford.edu/realsimple/faust_strings/Digitizing_CryBaby.html, figures
   14-16): its response with the pedal at heel, middle and toe, a sine sweep through a
   line-level audio interface. The curves below were read off those figures by eye
   (about +-0.5 dB, +-2 % in frequency). Their levels from one figure to the next were not
   kept (CCRMA's heel peak is ~22 dB above its toe peak, which no GCB-95 netlist does), so
   only the shape of each curve is compared: a free level offset per curve.
2. LCR-meter measurements of Dunlop wah inductors (pedalpcb.com forum thread "Wah
   inductors: no hype, just measurements", spreadsheet linked from its first post,
   Hantek 1832C at about 0.6 V): inductance, Q and copper resistance at 100 Hz..10 kHz.

The inductor's losses are modelled as one resistor in series with it (RLdc in
spice/gcb95.lib). The script prints that resistance as the inductor data give it, fits it
to CCRMA's curves, and checks that the pedal mapping in dsp/models/GCB95.cpp puts the peaks
where CCRMA measured them. Writes out/gcb95/fit.txt and out/gcb95/fit_ccrma.png.

    uv run reference/fit_gcb95.py
"""

from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from run_sweep import NGSPICE, OUT, metrics, netlist
from wahs import LINE, WAHS

WAH = WAHS["gcb95"]

# CCRMA, measured (solid) curves: (rad/s, dB), and the peak frequency read off each figure.
CCRMA = {
    "heel": (470, [(2000, 26.5), (2500, 34), (2950, 41.9), (3500, 35), (4000, 29.5), (5000, 23.5), (6000, 20),
                   (7000, 18), (8000, 16.3), (9000, 15), (10000, 13.8), (12000, 11.8), (14000, 10.3),
                   (16000, 9.1), (18000, 8.0)]),
    "middle": (860, [(2000, 13.3), (3000, 18.3), (4000, 23), (5000, 30), (5400, 31.0), (6000, 28), (7000, 22.7),
                     (8000, 20.2), (9000, 18), (10000, 16.2), (12000, 13.5), (14000, 11.8), (16000, 10.1),
                     (18000, 8.9)]),
    "toe": (2275, [(2000, -3), (3000, 0.3), (4000, 3), (6000, 7), (8000, 10.5), (10000, 13.8), (12000, 17.8),
                   (13000, 19), (14300, 19.6)]),
}
PEDAL = {"heel": 0.0, "middle": 0.5, "toe": 1.0}

# Dunlop inductors of the GCB-95 era, from the spreadsheet: L (mH) and Q at 400 Hz and 1 kHz,
# copper resistance (ohm).
INDUCTORS = {
    "black plastic, average": (689, 645, 28, 60, 11.7),
    "black plastic white dot, 1996": (686, 642, 22, 43, 17.5),
    "black plastic white dot, late 90s": (None, None, 22, 41, None),
    "black cylinder yellow dot, 1997": (666, 632, 22, 38, 17.9),
    "red Fasel toroid, average": (704, 666, 26, 52, 15.65),
    "yellow Fasel cup core": (701, 638, 16, 30, 13.9),
}

# The pedal mapping of dsp/models/GCB95.cpp (WahModel::pedalToPot).
TAPER_BASE, HEEL_ROTATION, TOE_ROTATION = 16.0, 0.89, 0.01
RL_CHOSEN = 100.0


def pedal_to_pot(pedal: float) -> float:
    r = HEEL_ROTATION + (TOE_ROTATION - HEEL_ROTATION) * pedal
    return (TAPER_BASE**r - 1) / (TAPER_BASE - 1)


def response(pot: float, rl: float) -> tuple[np.ndarray, np.ndarray]:
    cir_text = netlist(WAH, pot, LINE, False, analysis="ac dec 400 20 20k\nwrdata {out} v(out)")
    cir_text = cir_text.replace(f"params: Pot={pot}", f"params: Pot={pot} RLdc={rl}")
    with tempfile.TemporaryDirectory() as tmp:
        data, cir = Path(tmp) / "ac.txt", Path(tmp) / "wah.cir"
        cir.write_text(cir_text.replace("{out}", str(data)))
        subprocess.run([NGSPICE, "-b", str(cir)], check=True, capture_output=True)
        f, re, im = np.loadtxt(data, usecols=(0, 1, 2), unpack=True)
    return f, 20 * np.log10(np.hypot(re, im))


def pot_for_peak(target: float, rl: float) -> float:
    """The pot position whose peak is at target Hz (the peak falls as t rises), within 1e-3..1."""
    peak = lambda t: metrics(*response(t, rl))[0]
    if peak(1e-3) <= target:
        return 1e-3
    if peak(1.0) >= target:
        return 1.0
    lo, hi = np.log(1e-3), 0.0
    for _ in range(14):
        mid = (lo + hi) / 2
        lo, hi = (mid, hi) if peak(np.exp(mid)) > target else (lo, mid)
    return float(np.exp((lo + hi) / 2))


def shape_error(name: str, f: np.ndarray, db: np.ndarray) -> np.ndarray:
    """Simulated minus measured dB at CCRMA's points, less their mean (the level is not compared)."""
    e = np.array([np.interp(w / (2 * np.pi), f, db) - d for w, d in CCRMA[name][1]])
    return e - e.mean()


def main() -> None:
    lines = ["GCB-95 inductor losses and pedal taper from published measurements (reference/fit_gcb95.py)", ""]

    lines.append("1. Series loss resistance of measured Dunlop inductors (omega L / Q), ohm:")
    lines.append(f"   {'inductor':<36}{'400 Hz':>8}{'1 kHz':>8}{'copper':>8}")
    for name, (l400, l1k, q400, q1k, rdc) in INDUCTORS.items():
        l400, l1k = l400 or 690, l1k or 640
        r400, r1k = 2 * np.pi * 400 * l400 * 1e-3 / q400, 2 * np.pi * 1000 * l1k * 1e-3 / q1k
        lines.append(f"   {name:<36}{r400:>8.0f}{r1k:>8.0f}{(f'{rdc:.1f}' if rdc else '-'):>8}")
    lines.append("")

    lines.append("2. Fit to CCRMA's curves: pot position that puts each peak where measured, and the")
    lines.append("   shape error there (dB RMS, level offset removed), for each series resistance:")
    lines.append(f"   {'R (ohm)':>8}  " + "".join(f"{n:>16}" for n in CCRMA) + f"{'all':>8}")
    for rl in [1e-3, 40, 80, 100, 120, 150, 200]:
        errs, cells = [], []
        for name, (target, _) in CCRMA.items():
            t = pot_for_peak(target, rl)
            f, db = response(t, rl)
            e = shape_error(name, f, db)
            errs.append(e)
            cells.append(f"t {t:.3f} {np.sqrt(np.mean(e**2)):4.2f}")
        total = np.sqrt(np.mean(np.concatenate(errs) ** 2))
        lines.append(f"   {rl:>8.0f}  " + "".join(f"{c:>16}" for c in cells) + f"{total:>8.2f}")
    lines.append("")

    lines.append(f"3. Check: dsp/models/GCB95.cpp's pedal mapping with R = {RL_CHOSEN:.0f} ohm:")
    lines.append(f"   {'pedal':<8}{'pot t':>8}{'peak Hz':>9}{'CCRMA':>7}{'error':>8}{'Q':>6}{'shape dB':>10}")
    fig, axes = plt.subplots(1, 3, figsize=(16, 4.5))
    for ax, (name, (target, pts)) in zip(axes, CCRMA.items()):
        t = pedal_to_pot(PEDAL[name])
        f, db = response(t, RL_CHOSEN)
        fp, _, q = metrics(f, db)
        e = shape_error(name, f, db)
        cents = 1200 * np.log2(fp / target)
        lines.append(f"   {name:<8}{t:>8.4f}{fp:>9.0f}{target:>7}{cents:>+7.0f}c{q:>6.1f}"
                     f"{np.sqrt(np.mean(e**2)):>10.2f}")
        w = np.array([p[0] for p in pts]) / (2 * np.pi)
        d = np.array([p[1] for p in pts])
        offset = lambda f, db: np.mean(np.interp(w, f, db) - d)
        f0, db0 = response(pot_for_peak(target, 1e-3), 1e-3)
        ax.semilogx(f0, db0 - offset(f0, db0), ":", color="0.5", label="ideal inductor, same peak")
        ax.semilogx(f, db - offset(f, db), label=f"{RL_CHOSEN:.0f} ohm loss, pedal {PEDAL[name]:g}")
        ax.semilogx(w, d, "ko", ms=4, label="CCRMA, measured")
        ax.set_xlim(250, 3500)
        ax.set_ylim(d.min() - 8, d.max() + 4)
        ax.set_title(f"GCB-95, {name}")
        ax.set_xlabel("Hz")
        ax.grid(True, which="both", alpha=0.3)
        ax.legend(fontsize=8)
    axes[0].set_ylabel("dB (CCRMA's level)")
    fig.tight_layout()
    out = OUT / WAH.id
    fig.savefig(out / "fit_ccrma.png", dpi=120)
    plt.close(fig)

    text = "\n".join(lines) + "\n"
    (out / "fit.txt").write_text(text)
    print(text)


if __name__ == "__main__":
    main()
