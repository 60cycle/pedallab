"""Validate the echo engine (build/tools/echotool) against ngspice, per model.

- circuit: everything but the line, bucket-brigade chips or a tape, which SPICE does not have: its outputs
  are sines about their rest here, in both, whatever goes into them (echotool tran). A sine from
  the DC operating point; engine vs SPICE with the same transistor model, compared sample by
  sample at the output and at the chips' input pins, and by harmonics at the end.
- lfo: the rate and the swing of the voltage that turns the clock.

The lines themselves are checked against their makers' data: echotool chip, echotool tape.

Writes reference/out/<id>/validation.txt and dsp_vs_spice_transient.png.

    uv run --with numpy --with matplotlib plugins/echolab/reference/compare.py      # every model
    uv run --with numpy --with matplotlib plugins/echolab/reference/compare.py dm2
"""

from __future__ import annotations

import os
import re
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
from echoes import ECHOES, Echo

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SPICE = ROOT / "spice"
OUT = ROOT / "out"
TOOL = Path(os.environ.get("ECHOTOOL", REPO / "build" / "tools" / "echotool"))
FS = 96000.0
SECS = 0.2
WINDOW = 0.05  # the end: the last 50 ms
# rshunt: the engine's own 1e-12 S from every node to ground, for the nodes only capacitors hold
TOLERANCES = (".options reltol=1e-5 abstol=1e-12 vntol=1e-7 method=trap rshunt=1e12\n",
              ".options reltol=1e-4 abstol=1e-12 vntol=1e-6 method=trap rshunt=1e12\n")
# Typical passive single-coil pickup (core/dsp/Source.cpp, Source::SingleCoil), full volume.
GUITAR = "Rpu src p1 6k\nLpu p1 in 2.5\nCpu in 0 400p"
LINE = "Rs src in 1"
TWO_PI = "2 * 3.141592653589793"


def header(e: Echo) -> str:
    includes = "\n".join(f".include {SPICE / lib}" for lib in e.libs)
    return f"""* {e.name}
.include {ngspice.CORE_SPICE / 'transistors_em.lib'}
.include {ngspice.CORE_SPICE / 'opamps.lib'}
{includes}
"""


def tool(e: Echo, *args: str) -> str:
    return subprocess.run([str(TOOL), "--model", e.id, *args], check=True, capture_output=True, text=True).stdout


def rests(e: Echo) -> list[float]:
    """The chips' outputs with no signal: a formula of theirs, and only capacitors follow them."""
    return [float(v) for v in re.findall(r"output at rest (\S+) V", tool(e, "op"))]


def spice_tran(e: Echo, case: tuple, rest: list[float]) -> np.ndarray:
    label, pots, guitar, freq, amp, chip, chip_hz = case
    params = " ".join(f"{k}={t}" for k, t in zip(e.knobs, pots))
    step = 1.0 / FS / 4
    chips = range(1, e.chips + 1)
    sources = "\n".join(f"Bo{k} s{k} 0 V = {rest[k - 1]} + {chip} * sin({TWO_PI} * {chip_hz} * time)\n"
                        f"Ro{k} s{k} o{k} {e.chip_ohms}" for k in chips)
    pins = " ".join([f"o{k}" for k in chips] + [f"c{k}" for k in chips])
    d = ngspice.run(header(e) + f"""Bsig src 0 V = {amp} * sin({TWO_PI} * {freq} * time)
{GUITAR if guitar else LINE}
{sources}
Xecho in out {pins} {e.id} params: {params}
Rload out 0 1Meg
{{tol}}.control
tran {step} {SECS} 0 {step}
wrdata {{data}} v(out) {' '.join(f'v(c{k})' for k in chips)}
.endc
.end
""", f"{e.id} transient {label}", TOLERANCES)
    return np.column_stack([d[:, 0]] + [d[:, 2 * k + 1] for k in range(e.chips + 1)])


def dsp_tran(e: Echo, case: tuple) -> tuple[np.ndarray, str]:
    label, pots, guitar, freq, amp, chip, chip_hz = case
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        printed = tool(e, "tran", "single" if guitar else "line", str(FS), ",".join(map(str, pots)), str(freq), str(amp),
                       str(SECS), str(path), "chips", str(chip), str(chip_hz), "nocomp")
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return np.column_stack([d[:, 0], d[:, 2:3 + e.chips]]), printed.strip()


# (label, pots in knob order, through a single coil, Hz, input V peak, V peak on the chips' outputs, Hz)
CASES = {
    "dm2": [
        ("quiet", [0.5, 0.35, 0.6], False, 1000, 0.01, 0.0, 0),
        ("0.1 V", [0.5, 0.35, 0.6], False, 440, 0.1, 0.0, 0),
        ("hot", [0.5, 0.35, 0.6], False, 220, 0.5, 0.0, 0),
        ("very hot", [0.5, 0.35, 0.6], False, 220, 1.5, 0.0, 0),
        ("bass", [0.5, 0.35, 0.6], False, 82, 0.1, 0.0, 0),
        ("4 kHz", [0.5, 0.35, 0.6], False, 4000, 0.1, 0.0, 0),
        ("repeats", [0.5, 0.35, 0.6], False, 440, 0.0, 0.2, 440),
        ("repeats, full", [0.5, 1.0, 1.0], False, 440, 0.0, 0.4, 1200),
        ("repeats, 2.5 kHz", [0.5, 1.0, 1.0], False, 440, 0.0, 0.2, 2500),
        ("repeats, hot", [0.5, 1.0, 1.0], False, 440, 0.0, 0.9, 300),
        ("both", [0.5, 0.7, 0.8], False, 330, 0.1, 0.3, 700),
        ("single coil", [0.5, 0.35, 0.6], True, 220, 0.1, 0.0, 0),
    ],
    "memoryman": [
        ("quiet", [0.5, 0.1, 0.5, 0.1, 0.0], False, 1000, 0.01, 0.0, 0),
        ("0.1 V", [0.5, 0.1, 0.5, 0.1, 0.0], False, 440, 0.1, 0.0, 0),
        ("level full", [0.5, 0.1, 0.5, 1.0, 0.0], False, 220, 0.1, 0.0, 0),
        ("hot", [0.5, 0.1, 0.5, 0.3, 0.0], False, 220, 0.5, 0.0, 0),
        ("clipping", [0.5, 0.1, 0.0, 1.0, 0.0], False, 220, 1.0, 0.0, 0),
        ("bass", [0.5, 0.1, 0.5, 0.1, 0.0], False, 82, 0.1, 0.0, 0),
        ("4 kHz", [0.5, 0.1, 0.5, 0.1, 0.0], False, 4000, 0.1, 0.0, 0),
        ("repeats", [0.5, 0.1, 0.5, 0.1, 0.0], False, 440, 0.0, 0.2, 440),
        ("repeats, full", [0.5, 1.0, 1.0, 0.1, 0.0], False, 440, 0.0, 0.5, 1200),
        ("repeats, 3 kHz", [0.5, 1.0, 1.0, 0.1, 0.0], False, 440, 0.0, 0.3, 3000),
        ("repeats, hot", [0.5, 1.0, 1.0, 0.1, 0.0], False, 440, 0.0, 1.5, 300),
        ("both", [0.5, 0.4, 0.6, 0.2, 0.0], False, 330, 0.1, 0.3, 700),
        ("single coil", [0.5, 0.1, 0.5, 0.1, 0.0], True, 220, 0.1, 0.0, 0),
    ],
    "echoplex": [  # the play head gives a few millivolts
        ("quiet", [0.5, 0.1, 0.5, 0.1, 0.3], False, 1000, 0.01, 0.0, 0),
        ("0.1 V", [0.5, 0.1, 0.5, 0.1, 0.3], False, 440, 0.1, 0.0, 0),
        ("record full", [0.5, 0.1, 0.5, 1.0, 0.3], False, 440, 0.03, 0.0, 0),
        ("hot", [0.5, 0.1, 0.5, 0.1, 0.3], False, 220, 0.5, 0.0, 0),
        ("very hot", [0.5, 0.1, 0.5, 0.1, 0.3], False, 220, 1.5, 0.0, 0),
        ("bass", [0.5, 0.1, 0.5, 0.1, 0.3], False, 82, 0.1, 0.0, 0),
        ("5 kHz", [0.5, 0.1, 0.5, 0.1, 0.3], False, 5000, 0.1, 0.0, 0),
        ("repeats", [0.5, 0.1, 0.5, 0.1, 0.3], False, 440, 0.0, 0.002, 440),
        ("repeats, full", [0.5, 1.0, 1.0, 0.1, 0.3], False, 440, 0.0, 0.003, 1200),
        ("repeats, 5 kHz", [0.5, 1.0, 1.0, 0.1, 0.3], False, 440, 0.0, 0.003, 5000),
        ("repeats, hot", [0.5, 1.0, 1.0, 0.1, 0.3], False, 440, 0.0, 0.01, 700),
        ("both", [0.5, 0.4, 0.7, 0.2, 0.3], False, 330, 0.1, 0.002, 700),
        ("single coil", [0.5, 0.1, 0.5, 0.1, 0.3], True, 220, 0.1, 0.0, 0),
    ],
}


def run_case(e: Echo, case: tuple, rest: list[float]) -> dict:
    d, newton = dsp_tran(e, case)
    s = spice_tran(e, case, rest)
    ref = np.column_stack([np.interp(d[:, 0], s[:, 0], s[:, k]) for k in range(1, s.shape[1])])
    return {"case": case, "t": d[:, 0], "dsp": d[:, 1:], "spice": ref, "newton": newton.split(": ")[-1]}


# ---- LFO

LFO = [(1.0, 0, 5.0), (0.5, 0, 5.0), (1.0, 1, 1.5)]  # DEPTH's pot, the switch, seconds


def lfo_stats(t: np.ndarray, v: np.ndarray) -> tuple[float, float, float]:
    """Rate (Hz), lowest and highest over the second half."""
    t, v = t[t > t[-1] / 2], v[t > t[-1] / 2]
    mid = (v.max() + v.min()) / 2
    up = np.flatnonzero((v[:-1] < mid) & (v[1:] >= mid))
    at = t[up] + (mid - v[up]) / (v[up + 1] - v[up]) * (t[up + 1] - t[up])
    return (len(at) - 1) / (at[-1] - at[0]), v.min(), v.max()


def run_lfo(e: Echo, depth: float, mode: int, secs: float) -> tuple:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "l.csv"
        tool(e, "lfo", str(depth), "down" if mode else "up", str(secs), str(path))
        dsp = np.loadtxt(path, delimiter=",", skiprows=1)
    d = ngspice.run(header(e) + f"""Vcc vcc 0 DC {e.lfo}
Vkick kick 0 PWL(0 0 1u 1 170u 1 171u 0)
Xlfo lfo y vcc kick {e.id}_lfo params: Depth={depth} Mode={mode}
{{tol}}.control
tran 50u {secs} 0 50u
wrdata {{data}} v(lfo,y)
.endc
.end
""", f"{e.id} lfo {depth} {mode}", TOLERANCES)
    return depth, mode, lfo_stats(dsp[:, 0], dsp[:, 1]), lfo_stats(d[:, 0], d[:, 1])


def validate(e: Echo, results: list[dict], lfos: list[tuple]) -> str:
    pins = [f"pin {k}" for k in range(1, e.chips + 1)] if e.chips > 1 else ["pin"]
    lines = [f"{e.name}: engine vs SPICE (same transistor model), everything but the line, whose outputs "
             f"are given ('chip' V peak), from rest, {SECS * 1e3:.0f} ms at {FS / 1e3:.0f} kHz; 'out' the output and "
             "'pin' the chips' inputs (a tape's: the record head's current on its resistance) over the whole run, as RMS error against SPICE's AC RMS",
             f"  {'case':<16} {'pots':<18} {'Hz':>5} {'in Vpk':>7} {'chip Vpk':>8} {'out Vpk':>8} {'out':>7} "
             + " ".join(f"{p:>7}" for p in pins) + "   harmonics H1..H5 dBV at the end: DSP / SPICE   (Newton)"]
    cols = (len(results) + 2) // 3
    fig, axes = plt.subplots(3, cols, figsize=(5 * cols, 11))
    worst = 0.0
    for ax, r in zip(axes.flat, results):
        label, pots, guitar, freq, amp, chip, chip_hz = r["case"]
        t, yd, ys = r["t"], r["dsp"], r["spice"]
        end = t > SECS - WINDOW
        errors = [ngspice.rms_error(yd[:, k], ys[:, k]) for k in range(yd.shape[1])]
        # a pin with next to nothing on it (the second chip's, the first held still) has nothing to compare
        heard = [np.std(ys[:, k]) > 1e-4 for k in range(yd.shape[1])]
        worst = max(worst, *(x for x, h in zip(errors, heard) if h))
        f0 = freq if amp > 0 else chip_hz
        hd, hs = ngspice.harmonics(yd[end, 0], f0, FS), ngspice.harmonics(ys[end, 0], f0, FS)
        lines.append(f"  {label:<16} {','.join(f'{p:g}' for p in pots):<18} {f0:>5.0f} {amp:>7g} {chip:>8g} "
                     f"{np.max(np.abs(ys[end, 0] - ys[end, 0].mean())):>8.4f} "
                     + " ".join(f"{100 * x:>6.2f}%" if h else f"{'-':>7}" for x, h in zip(errors, heard)) + "   "
                     + " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs)) + f"   ({r['newton']})")
        ax.plot(t * 1e3, ys[:, 0], color="0.6", lw=2, label="SPICE")
        ax.plot(t * 1e3, yd[:, 0], color="C0", lw=0.6, label="DSP")
        ax.set_title(f"{label}: {amp:g} Vpk in, {chip:g} Vpk back", fontsize=9)
        ax.set_xlabel("ms")
        ax.grid(alpha=0.3)
    axes.flat[0].set_ylabel("V out")
    axes.flat[0].legend()
    fig.tight_layout()
    fig.savefig(ngspice.out_dir(OUT, e.id) / "dsp_vs_spice_transient.png", dpi=80)
    plt.close(fig)
    lines.append(f"  worst: {100 * worst:.2f}% of SPICE's AC rms")
    if lfos:
        lines.append("  lfo: rate and swing of the voltage into the clock, over its second half (DSP / SPICE)")
    for depth, mode, (rd, lod, hid), (rs, los, his) in lfos:
        lines.append(f"    depth {depth:g}, switch {'down' if mode else 'up'}: {rd:6.3f} / {rs:6.3f} Hz "
                     f"({100 * (rd / rs - 1):+.2f}%), {lod:.3f}..{hid:.3f} / {los:.3f}..{his:.3f} V")
    return "\n".join(lines)


if __name__ == "__main__":
    unknown = [a for a in sys.argv[1:] if a not in ECHOES]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(ECHOES)}")
    chosen = [ECHOES[a] for a in sys.argv[1:]] or list(ECHOES.values())
    ngspice.binary()  # fetched once, before the threads
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        jobs, lfos = {}, {}
        for e in chosen:
            rest = rests(e)
            jobs[e.id] = [pool.submit(run_case, e, case, rest) for case in CASES[e.id]]
            lfos[e.id] = [pool.submit(run_lfo, e, *args) for args in LFO] if e.lfo else []
        for e in chosen:
            text = validate(e, [j.result() for j in jobs[e.id]], [j.result() for j in lfos[e.id]])
            print(text)
            (ngspice.out_dir(OUT, e.id) / "validation.txt").write_text(text + "\n")
