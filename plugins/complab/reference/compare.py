"""Validate the compressor engine (build/tools/comptool) against ngspice, per model.

A sine from the DC operating point, which finds the compressor at rest (full gain), so the attack
is in every case; some step the level down half way, for the release. Engine vs SPICE with the same
transistor models, compared sample by sample over the whole run (the attack and the release with
it) and over its end, by harmonics there, and by the level along the way.

Writes reference/out/<id>/validation.txt and dsp_vs_spice_transient.png.

    uv run --with numpy --with matplotlib plugins/complab/reference/compare.py      # every model
    uv run --with numpy --with matplotlib plugins/complab/reference/compare.py dynacomp
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "core" / "spice"))
import ngspice
from comps import COMPS, Comp

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SPICE = ROOT / "spice"
OUT = ROOT / "out"
TOOL = Path(os.environ.get("COMPTOOL", REPO / "build" / "tools" / "comptool"))
FS = 96000.0
SECS = 0.6
WINDOW = 0.05  # the end: the last 50 ms
TOLERANCES = (".options reltol=1e-5 abstol=1e-13 vntol=1e-8 method=trap\n",
              ".options reltol=1e-5 abstol=1e-12 vntol=1e-7 method=trap\n",
              ".options reltol=1e-4 abstol=1e-12 vntol=1e-6 method=trap\n")
# Typical passive single-coil pickup (core/dsp/Source.cpp, Source::SingleCoil), full volume.
GUITAR = "Rpu src p1 6k\nLpu p1 in 2.5\nCpu in 0 400p"
LINE = "Rs src in 1"


def spice_tran(c: Comp, pots: list[float], guitar: bool, freq: float, amp: float, amp2: float) -> tuple[np.ndarray, np.ndarray]:
    params = " ".join(f"{k}={t}" for k, t in zip(c.knobs, pots))
    step = 1.0 / FS / 4
    includes = "\n".join(f".include {SPICE / lib}" for lib in c.libs)
    d = ngspice.run(f"""* {c.name}
.include {ngspice.CORE_SPICE / 'transistors_em.lib'}
.include {ngspice.CORE_SPICE / 'opamps.lib'}
{includes}
Vcc vcc 0 DC {c.vcc}
Bsig src 0 V = (time < {SECS / 2} ? {amp} : {amp2}) * sin(2 * 3.141592653589793 * {freq} * time)
{GUITAR if guitar else LINE}
Xcomp in out vcc {c.id} params: {params}
Rload out 0 1Meg
{{tol}}.control
tran {step} {SECS} 0 {step}
wrdata {{data}} v(out)
.endc
.end
""", f"{c.id} transient {pots} {freq} Hz {amp} -> {amp2} V", TOLERANCES)
    return d[:, 0], d[:, 1]


def dsp_tran(c: Comp, pots: list[float], guitar: bool, freq: float, amp: float, amp2: float) -> tuple[np.ndarray, np.ndarray, str]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        r = subprocess.run([str(TOOL), "--model", c.id, "tran", "single" if guitar else "line", str(FS),
                            ",".join(map(str, pots)), str(freq), str(amp), str(SECS), str(path), str(amp2),
                            str(SECS / 2), "nocomp"], check=True, capture_output=True, text=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 2], r.stdout.strip()


# (label, pots in knob order, through a single coil, Hz, input V peak, from half way on)
OTA = [
    ("sustain 0, quiet", [1.0, 0.0], False, 1000, 0.01, 0.01),
    ("sustain 0.5", [1.0, 0.5], False, 220, 0.1, 0.1),
    ("sustain 0.9", [1.0, 0.9], False, 220, 0.1, 0.1),
    ("sustain 1, quiet", [1.0, 1.0], False, 1000, 0.002, 0.002),
    ("sustain 1", [1.0, 1.0], False, 1000, 0.1, 0.1),
    ("sustain 1, hot", [1.0, 1.0], False, 220, 1.0, 1.0),
    ("5 kHz", [1.0, 0.9], False, 5000, 0.1, 0.1),
    ("release", [1.0, 0.9], False, 220, 0.3, 0.01),
    ("output 0.3", [0.3, 0.9], False, 220, 0.1, 0.1),
    ("single coil", [1.0, 0.9], True, 220, 0.1, 0.1),
]
CASES = {
    "dynacomp": OTA,
    "ross": OTA,
    "squeezer": [
        ("quiet", [1.0], False, 1000, 0.01, 0.01),
        ("at threshold", [1.0], False, 1000, 0.05, 0.05),
        ("0.1 V", [1.0], False, 220, 0.1, 0.1),
        ("0.3 V", [1.0], False, 220, 0.3, 0.3),
        ("hot", [1.0], False, 1000, 1.0, 1.0),
        ("5 kHz", [1.0], False, 5000, 0.1, 0.1),
        ("release", [1.0], False, 220, 0.3, 0.01),
        ("volume 0.3", [0.3], False, 220, 0.1, 0.1),
        ("single coil", [1.0], True, 220, 0.1, 0.1),
    ],
    "diamond": [
        ("quiet", [1.0, 0.5, 0.5], False, 1000, 0.01, 0.01),
        ("compression 0", [1.0, 0.0, 0.5], False, 220, 0.3, 0.3),
        ("compression 0.5", [1.0, 0.5, 0.5], False, 220, 0.1, 0.1),
        ("compression 1", [1.0, 1.0, 0.5], False, 1000, 0.1, 0.1),
        ("hot", [1.0, 0.5, 0.5], False, 220, 1.0, 1.0),
        ("5 kHz", [1.0, 0.7, 0.5], False, 5000, 0.1, 0.1),
        ("release", [1.0, 0.7, 0.5], False, 220, 0.3, 0.01),
        ("bass", [1.0, 0.5, 0.0], False, 220, 0.1, 0.1),
        ("treble", [1.0, 0.5, 1.0], False, 5000, 0.1, 0.1),
        ("volume 0.3", [0.3, 0.7, 0.5], False, 220, 0.1, 0.1),
        ("single coil", [1.0, 0.7, 0.5], True, 220, 0.1, 0.1),
    ],
}


def levels(y: np.ndarray) -> np.ndarray:
    """The level (dB, AC RMS) of each 10 ms."""
    n = int(FS * 0.01)
    parts = y[: len(y) // n * n].reshape(-1, n)
    return 20 * np.log10(parts.std(axis=1) + 1e-9)


def run_case(c: Comp, case: tuple) -> dict:
    label, pots, guitar, freq, amp, amp2 = case
    td, yd, newton = dsp_tran(c, pots, guitar, freq, amp, amp2)
    ts, ys = spice_tran(c, pots, guitar, freq, amp, amp2)
    return {"case": case, "t": td, "dsp": yd, "spice": np.interp(td, ts, ys), "newton": newton.split(": ")[-1]}


def validate(c: Comp, results: list[dict]) -> str:
    lines = [f"{c.name}: engine vs SPICE (same transistor model), a sine from rest, {SECS * 1e3:.0f} ms at "
             f"{FS / 1e3:.0f} kHz; 'all' over the whole run, 'end' over its last {WINDOW * 1e3:.0f} ms, 'level' the "
             "largest difference in level over any 10 ms",
             f"  {'case':<17} {'pots':<8} {'Hz':>5} {'in Vpk':>12} {'out Vpk':>8} {'all':>7} {'end':>7} {'level':>8}   "
             "harmonics H1..H5 dBV at the end: DSP / SPICE   (Newton)"]
    cols = (len(results) + 2) // 3
    fig, axes = plt.subplots(3, cols, figsize=(5 * cols, 11))
    worst, worst_level = 0.0, 0.0
    for ax, r in zip(axes.flat, results):
        label, pots, guitar, freq, amp, amp2 = r["case"]
        t, yd, ys = r["t"], r["dsp"], r["spice"]
        end = t > SECS - WINDOW
        whole, last = ngspice.rms_error(yd, ys), ngspice.rms_error(yd[end], ys[end])
        level = float(np.max(np.abs(levels(yd) - levels(ys))))
        worst, worst_level = max(worst, whole, last), max(worst_level, level)
        hd, hs = ngspice.harmonics(yd[end], freq, FS), ngspice.harmonics(ys[end], freq, FS)
        volts = f"{amp:g}" if amp == amp2 else f"{amp:g}->{amp2:g}"
        lines.append(f"  {label:<17} {','.join(f'{p:g}' for p in pots):<8} {freq:>5.0f} {volts:>12} "
                     f"{np.max(np.abs(ys[end])):>8.3f} {100 * whole:>6.2f}% {100 * last:>6.2f}% {level:>5.2f} dB   "
                     + " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs)) + f"   ({r['newton']})")
        ax.plot(t * 1e3, ys, color="0.6", lw=2, label="SPICE")
        ax.plot(t * 1e3, yd, color="C0", lw=0.6, label="DSP")
        ax.set_title(f"{label}: {volts} Vpk, {freq} Hz", fontsize=9)
        ax.set_xlabel("ms")
        ax.grid(alpha=0.3)
    axes.flat[0].set_ylabel("V out")
    axes.flat[0].legend()
    fig.tight_layout()
    fig.savefig(ngspice.out_dir(OUT, c.id) / "dsp_vs_spice_transient.png", dpi=80)
    plt.close(fig)
    lines.append(f"  worst: {100 * worst:.2f}% of the SPICE output's AC rms, {worst_level:.2f} dB")
    return "\n".join(lines)


if __name__ == "__main__":
    unknown = [a for a in sys.argv[1:] if a not in COMPS]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(COMPS)}")
    chosen = [COMPS[a] for a in sys.argv[1:]] or list(COMPS.values())
    ngspice.binary()  # fetched once, before the threads
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        jobs = {c.id: [pool.submit(run_case, c, case) for case in CASES[c.id]] for c in chosen}
        for c in chosen:
            text = validate(c, [j.result() for j in jobs[c.id]])
            print(text)
            (ngspice.out_dir(OUT, c.id) / "validation.txt").write_text(text + "\n")
