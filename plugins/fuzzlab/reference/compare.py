"""Validate the fuzz engine (build/tools/fuzztool) against ngspice, per fuzz model.

Sine bursts at several levels, knob settings and guitar volumes, engine vs SPICE with the
same transistor model, compared sample by sample and by harmonics. Starts both from the DC
operating point, so the coupling capacitors' settling is part of what is compared.

Writes reference/out/<id>/validation.txt and dsp_vs_spice_transient.png.

    uv run --with numpy --with matplotlib plugins/fuzzlab/reference/compare.py      # every model
    uv run --with numpy --with matplotlib plugins/fuzzlab/reference/compare.py fuzzface_si
"""

from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from fuzzes import FUZZES, GUITAR, LINE, Fuzz

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SPICE = ROOT / "spice"
CORE_SPICE = REPO / "core" / "spice"
OUT = ROOT / "out"
TOOL = REPO / "build" / "tools" / "fuzztool"
NGSPICE = subprocess.run([str(REPO / "tools" / "get-ngspice.sh")], check=True, capture_output=True,
                         text=True).stdout.strip()
FS = 96000.0
SECS = 0.3
WINDOW = 0.05  # the last 50 ms are compared


def out_dir(fz: Fuzz) -> Path:
    d = OUT / fz.id
    d.mkdir(parents=True, exist_ok=True)
    return d


def spice_tran(fz: Fuzz, pots: list[float], gvol: float | None, freq: float, amp: float) -> tuple[np.ndarray, np.ndarray]:
    """pots: the knobs' positions; gvol: the guitar volume's (None: line source)."""
    params = " ".join(f"{k}={t}" for k, t in zip(fz.knobs, pots))
    source = LINE if gvol is None else GUITAR.replace("GVOL", str(gvol))
    step = 1.0 / FS / 4
    with tempfile.TemporaryDirectory() as tmp:
        data, cir = Path(tmp) / "t.txt", Path(tmp) / "t.cir"
        for tol in (".options reltol=1e-6 abstol=1e-14 vntol=1e-9 method=trap\n",
                    ".options reltol=1e-5 abstol=1e-13 vntol=1e-8 method=trap\n",
                    # the Big Muff's 39k-1u input behind the pickup: a timestep collapse at
                    # the start unless the absolute tolerances are looser still
                    ".options reltol=1e-5 abstol=1e-12 vntol=1e-7 method=trap\n",
                    # the Octavia's coupling cap in series with the transformer's inductance:
                    # the step size collapses at the start unless abstol is looser still
                    ".options reltol=1e-5 abstol=1e-11 vntol=1e-7 method=trap\n"):
            cir.write_text(f"""* {fz.name}
.include {CORE_SPICE / 'transistors_em.lib'}
.include {SPICE / fz.lib}
Vcc vcc 0 DC {fz.vcc}
Vsig src 0 DC 0 SIN(0 {amp} {freq})
{source}
Xfuzz in out vcc {fz.id} params: {params}
Rload out 0 1Meg
{tol}.control
tran {step} {SECS} 0 {step}
wrdata {data} v(out)
.endc
.end
""")
            if subprocess.run([NGSPICE, "-b", str(cir)], capture_output=True).returncode == 0:
                break
        else:
            raise RuntimeError(f"ngspice transient failed: {fz.id} {pots} {gvol} {freq} Hz {amp} V")
        t, y = np.loadtxt(data, usecols=(0, 1), unpack=True)
    return t, y


def dsp_tran(fz: Fuzz, pots: list[float], gvol: float | None, freq: float, amp: float) -> tuple[np.ndarray, np.ndarray, str]:
    source = "line" if gvol is None else "single"
    positions = ",".join(str(t) for t in [*pots, 1.0 if gvol is None else gvol])
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        r = subprocess.run([str(TOOL), "--model", fz.id, "tran", source, str(FS), positions, str(freq), str(amp),
                            str(SECS), str(path), "nocomp"], check=True, capture_output=True, text=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 2], r.stdout.strip()


def harmonics(y: np.ndarray, freq: float, n: int = 5) -> np.ndarray:
    """Levels (dBV) of the fundamental and harmonics over a whole number of periods."""
    per = FS / freq
    periods = int(len(y) // per)
    seg = y[-int(round(periods * per)):]
    win = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft((seg - seg.mean()) * win)) / (np.sum(win) / 2)
    bins = [int(round(h * freq * len(seg) / FS)) for h in range(1, n + 1)]
    return 20 * np.log10(np.array([spec[b - 2:b + 3].max() for b in bins]) + 1e-15)


# (label, pots in knob order, guitar volume or None for line, Hz, input V peak)
CASES = {
    "fuzzface_si": [
        ("fuzz 0, quiet", [1.0, 0.0], None, 220, 0.01),
        ("fuzz 0, loud", [1.0, 0.0], None, 220, 0.3),
        ("fuzz 0.5", [1.0, 0.5], None, 220, 0.1),
        ("fuzz 1, quiet", [1.0, 1.0], None, 220, 0.003),
        ("fuzz 1", [1.0, 1.0], None, 220, 0.1),
        ("fuzz 1, hot", [1.0, 1.0], None, 1000, 1.0),
        # single coil; guitar volume 5 is pot position 0.1 (audio taper)
        ("guitar vol 10", [1.0, 1.0], 1.0, 220, 0.1),
        ("guitar vol 5", [1.0, 1.0], 0.1, 220, 0.03),
        ("guitar vol 5, hot", [1.0, 1.0], 0.1, 220, 0.3),
        ("guitar, fuzz 0.5", [1.0, 0.5], 0.1, 220, 0.1),
    ],
    "fuzzface_ge": [
        ("fuzz 0, quiet", [1.0, 0.0], None, 220, 0.01),
        ("fuzz 0, loud", [1.0, 0.0], None, 220, 0.3),
        ("fuzz 0.5", [1.0, 0.5], None, 220, 0.1),
        ("fuzz 1, quiet", [1.0, 1.0], None, 220, 0.003),
        ("fuzz 1", [1.0, 1.0], None, 220, 0.1),
        ("fuzz 1, hot", [1.0, 1.0], None, 1000, 1.0),
        # single coil; guitar volume 5 is pot position 0.1 (audio taper)
        ("guitar vol 10", [1.0, 1.0], 1.0, 220, 0.1),
        ("guitar vol 5", [1.0, 1.0], 0.1, 220, 0.03),
        ("guitar vol 5, hot", [1.0, 1.0], 0.1, 220, 0.3),
        ("guitar, fuzz 0.5", [1.0, 0.5], 0.1, 220, 0.1),
    ],
    "octavia": [
        ("boost 1, quiet", [1.0, 1.0], None, 220, 0.003),
        ("boost 1", [1.0, 1.0], None, 220, 0.1),
        ("boost 1, 1 kHz", [1.0, 1.0], None, 1000, 0.1),
        ("boost 1, hot", [1.0, 1.0], None, 1000, 1.0),
        ("boost 0.5", [1.0, 0.5], None, 220, 0.1),
        ("boost 0", [1.0, 0.0], None, 220, 0.1),
        ("volume 0.3", [0.3, 1.0], None, 220, 0.1),
        ("guitar vol 10", [1.0, 1.0], 1.0, 220, 0.1),
        ("guitar vol 5", [1.0, 1.0], 0.1, 220, 0.03),
        ("guitar vol 5, hot", [1.0, 1.0], 0.1, 220, 0.3),
    ],
    "rangemaster": [
        ("boost 1, quiet", [1.0], None, 1000, 0.003),
        ("boost 1, 220 Hz", [1.0], None, 220, 0.1),
        ("boost 1, 1 kHz", [1.0], None, 1000, 0.1),
        ("boost 1, 3 kHz", [1.0], None, 3000, 0.1),
        ("boost 1, hot", [1.0], None, 1000, 0.5),
        ("boost 0.5", [0.5], None, 1000, 0.1),
        ("boost 0.1", [0.1], None, 1000, 0.1),
        ("guitar vol 10", [1.0], 1.0, 1000, 0.1),
        ("guitar vol 5", [1.0], 0.1, 1000, 0.1),
    ],
    "tonebender_mk2": [
        ("attack 0, quiet", [1.0, 0.0], None, 220, 0.003),
        ("attack 0", [1.0, 0.0], None, 220, 0.1),
        ("attack 0.5", [1.0, 0.5], None, 220, 0.1),
        ("attack 1, quiet", [1.0, 1.0], None, 220, 0.003),
        ("attack 1", [1.0, 1.0], None, 220, 0.1),
        ("attack 1, 1 kHz", [1.0, 1.0], None, 1000, 0.1),
        ("attack 1, hot", [1.0, 1.0], None, 1000, 1.0),
        ("guitar vol 10", [1.0, 1.0], 1.0, 220, 0.1),
        ("guitar vol 5", [1.0, 1.0], 0.1, 220, 0.03),
        ("guitar vol 5, hot", [1.0, 1.0], 0.1, 220, 0.3),
        ("level 0.3", [0.3, 1.0], None, 220, 0.1),
    ],
    "bigmuff": [
        ("sustain 0, quiet", [1.0, 0.0, 0.5], None, 220, 0.01),
        ("sustain 0, loud", [1.0, 0.0, 0.5], None, 220, 0.3),
        ("sustain 0.5", [1.0, 0.5, 0.5], None, 220, 0.1),
        ("sustain 1, quiet", [1.0, 1.0, 0.5], None, 220, 0.003),
        ("sustain 1", [1.0, 1.0, 0.5], None, 1000, 0.1),  # ElectroSmash's test: 1 kHz, 200 mVpp
        ("sustain 1, hot", [1.0, 1.0, 0.5], None, 1000, 1.0),
        ("tone bass", [1.0, 1.0, 0.0], None, 220, 0.1),
        ("tone treble", [1.0, 1.0, 1.0], None, 220, 0.1),
        ("guitar vol 10", [1.0, 1.0, 0.5], 1.0, 220, 0.1),
        ("guitar vol 5", [1.0, 1.0, 0.5], 0.1, 220, 0.03),
        ("volume 0.3", [0.3, 1.0, 0.5], None, 220, 0.1),
    ],
}


def validate(fz: Fuzz) -> str:
    lines = [f"{fz.name}: engine vs SPICE (same transistor model), sine from the DC operating point, "
             f"{SECS * 1e3:.0f} ms, compared over the last {WINDOW * 1e3:.0f} ms at {FS / 1e3:.0f} kHz",
             f"  {'case':<18} {'pots':<10} {'gvol':>5} {'Hz':>5} {'in Vpk':>7} {'out Vpk':>8} {'rms err':>8}   "
             "harmonics H1..H5 dBV: DSP / SPICE   (Newton)"]
    cases = CASES[fz.id]
    cols = (len(cases) + 2) // 3
    fig, axes = plt.subplots(3, cols, figsize=(5 * cols, 11))
    worst = 0.0
    for ax, (label, pots, gvol, freq, amp) in zip(axes.flat, cases):
        td, yd, newton = dsp_tran(fz, pots, gvol, freq, amp)
        ts, ys = spice_tran(fz, pots, gvol, freq, amp)
        ysi = np.interp(td, ts, ys)
        win = td > SECS - WINDOW
        ac = ysi[win] - ysi[win].mean()
        err = np.sqrt(np.mean((yd[win] - ysi[win]) ** 2)) / np.sqrt(np.mean(ac ** 2))
        worst = max(worst, err)
        hd, hs = harmonics(yd[win], freq), harmonics(ysi[win], freq)
        hstr = " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs))
        g = "line" if gvol is None else f"{gvol:g}"
        lines.append(f"  {label:<18} {','.join(f'{p:g}' for p in pots):<10} {g:>5} {freq:>5.0f} {amp:>7.3f} "
                     f"{np.max(np.abs(ysi[win])):>8.3f} {100 * err:>7.2f}%   {hstr}   ({newton.split(': ')[-1]})")
        show = td > SECS - 3.0 / freq
        ax.plot(td[show] * 1e3, ysi[show], color="0.6", lw=3, label="SPICE")
        ax.plot(td[show] * 1e3, yd[show], color="C3", lw=1, label="DSP")
        ax.set_title(f"{label}: {amp} Vpk, {freq} Hz", fontsize=9)
        ax.set_xlabel("ms")
        ax.grid(alpha=0.3)
    axes.flat[0].set_ylabel("V out")
    axes.flat[0].legend()
    fig.tight_layout()
    fig.savefig(out_dir(fz) / "dsp_vs_spice_transient.png", dpi=100)
    plt.close(fig)
    lines.append(f"  worst rms error: {100 * worst:.2f}% of the SPICE output's AC rms")
    return "\n".join(lines)


if __name__ == "__main__":
    unknown = [a for a in sys.argv[1:] if a not in FUZZES]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(FUZZES)}")
    for fz in [FUZZES[a] for a in sys.argv[1:]] or FUZZES.values():
        text = validate(fz)
        print(text)
        (out_dir(fz) / "validation.txt").write_text(text + "\n")
