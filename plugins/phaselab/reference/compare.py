"""Validate the phaser engine (build/tools/phasetool) against ngspice, per phaser model.

Three checks, engine vs SPICE with the same transistor and JFET models:

- response: the small-signal frequency response with the controls held at DC voltages (the
  sweep stopped at several points), per Mode position: the notches and the gain around them.
- transient: sine bursts from the DC operating point at several levels, controls and modes,
  compared sample by sample and by harmonics (the JFETs' and Q5's distortion, the op-amps'
  clipping).
- lfo: the LFO alone, at several SPEED settings: its rate and the control's range.

Writes reference/out/<id>/validation.txt, dsp_vs_spice_response.png and
dsp_vs_spice_transient.png.

    uv run --with numpy --with matplotlib plugins/phaselab/reference/compare.py      # every model
    uv run --with numpy --with matplotlib plugins/phaselab/reference/compare.py phase90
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

from phasers import PHASERS, Phaser, taper

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SPICE = ROOT / "spice"
CORE_SPICE = REPO / "core" / "spice"
OUT = ROOT / "out"
TOOL = REPO / "build" / "tools" / "phasetool"
NGSPICE = subprocess.run([str(REPO / "tools" / "get-ngspice.sh")], check=True, capture_output=True,
                         text=True).stdout.strip()
FS = 96000.0
SECS = 0.3
WINDOW = 0.05  # the last 50 ms are compared
GUITAR = ("Rpu src p1 6k\nLpu p1 in 2.5\nCpu in 0 400p")  # core/dsp/Source.cpp, SingleCoil, no volume pot
LINE = "Rs src in 1"


def out_dir(p: Phaser) -> Path:
    d = OUT / p.id
    d.mkdir(parents=True, exist_ok=True)
    return d


def run_spice(body: str, data: Path, what: str) -> np.ndarray:
    """Runs a deck, looser tolerances until ngspice finds the operating point by Newton's method.
    Its last resort, a pseudo-transient, can stop at the wrong point (abstol 1e-14 here)."""
    with tempfile.TemporaryDirectory() as tmp:
        cir = Path(tmp) / "t.cir"
        for tol in (".options reltol=1e-6 abstol=1e-12 vntol=1e-9 method=trap\n",
                    ".options reltol=1e-5 abstol=1e-12 vntol=1e-7 method=trap\n"):
            cir.write_text(body.replace("{tol}", tol))
            r = subprocess.run([NGSPICE, "-b", str(cir)], capture_output=True, text=True)
            if r.returncode == 0 and data.exists() and "source stepping failed" not in r.stdout + r.stderr:
                return np.loadtxt(data)
    raise RuntimeError(f"ngspice failed: {what}")


def header(p: Phaser) -> str:
    return (f"* {p.name}\n.include {CORE_SPICE / 'transistors_em.lib'}\n.include {CORE_SPICE / 'opamps.lib'}\n"
            f".include {SPICE / p.lib}\nVcc vcc 0 DC {p.vcc}\n")


def controls(p: Phaser, volts: float) -> str:
    return "\n".join(f"V{c} {c} 0 DC {volts}" for c in p.controls)


# ---- response

def spice_response(p: Phaser, mode: int, volts: float) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "r.txt"
        d = run_spice(header(p) + f"""Vsig in 0 DC 0 AC 1
{controls(p, volts)}
X1 in out vcc {' '.join(p.controls)} {p.id} params: Mode={mode}
Rload out 0 1Meg
{{tol}}.control
ac dec 96 20 20k
wrdata {data} vdb(out)
.endc
.end
""", data, f"{p.id} ac {mode} {volts}")
    return d[:, 0], d[:, 1]


def dsp_response(p: Phaser, mode: int, volts: float) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "r.csv"
        subprocess.run([str(TOOL), "--model", p.id, "response", str(FS), str(mode), str(volts), str(path)],
                       check=True, capture_output=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 1]


def notches(f: np.ndarray, db: np.ndarray) -> list[float]:
    k = np.where((db[1:-1] < db[:-2]) & (db[1:-1] < db[2:]) & (db[1:-1] < -6))[0] + 1
    return [float(f[i]) for i in k]


# The controls for the response checks: the bottom of the sweep (pinch-off), its middle, its
# top, and past it (the models' default trims sweep the gates over about 2.5 .. 2.8 V on the
# Phase 90, 1.5 .. 1.9 V on the Phase 45).
RESPONSE = {"phase90": [2.45, 2.55, 2.65, 2.8, 3.0], "phase45": [1.45, 1.55, 1.65, 1.8, 2.0]}


def check_responses(p: Phaser) -> tuple[list[str], float]:
    lines = [f"  response, line source, controls held; gain error where SPICE is above -20 dB, 30 Hz .. 10 kHz",
             "  (a notch above 5 kHz sits lower in the engine, by the trapezoidal rule's frequency warping at",
             "  96 kHz: 1 % at 5 kHz, 3 % at 8 kHz, a quarter of that at 192 kHz; the error is where the gain",
             "  is steepest, on its slopes)"]
    fig, axes = plt.subplots(1, p.modes, figsize=(7 * p.modes, 5), squeeze=False)
    worst = 0.0
    for ax, mode in zip(axes.flat, range(p.modes)):
        for i, volts in enumerate(RESPONSE[p.id]):
            fs_, ds = spice_response(p, mode, volts)
            fd, dd = dsp_response(p, mode, volts)
            di = np.interp(fs_, fd, dd)
            band = (fs_ >= 30) & (fs_ <= 10e3) & (ds > -20)
            err = float(np.max(np.abs(di[band] - ds[band])))
            worst = max(worst, err)
            ns, nd = notches(fs_, ds), notches(fd, dd)
            pairs = "  ".join(f"{a:.0f}/{b:.0f}" for a, b in zip(nd, ns))
            lines.append(f"    mode {mode}, control {volts:.2f} V: max error {err:.3f} dB; notches Hz DSP/SPICE  {pairs}")
            ax.semilogx(fs_, ds, color="0.6", lw=3, label="SPICE" if i == 0 else None)
            ax.semilogx(fd, dd, color=f"C{i}", lw=1, label=f"DSP, {volts} V")
        ax.set_title(f"{p.name}{f', mode {mode}' if p.modes > 1 else ''}: response at held controls")
        ax.set_xlabel("Hz")
        ax.set_ylabel("dB")
        ax.set_ylim(-45, 15)
        ax.grid(alpha=0.3, which="both")
        ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(out_dir(p) / "dsp_vs_spice_response.png", dpi=100)
    plt.close(fig)
    return lines, worst


# ---- transient

def spice_tran(p: Phaser, mode: int, volts: float, single: bool, freq: float, amp: float):
    step = 1.0 / FS / 4
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "t.txt"
        d = run_spice(header(p) + f"""Vsig src 0 DC 0 SIN(0 {amp} {freq})
{GUITAR if single else LINE}
{controls(p, volts)}
X1 in out vcc {' '.join(p.controls)} {p.id} params: Mode={mode}
Rload out 0 1Meg
{{tol}}.control
tran {step} {SECS} 0 {step}
wrdata {data} v(out)
.endc
.end
""", data, f"{p.id} tran {mode} {volts} {freq} {amp}")
    return d[:, 0], d[:, 1]


def dsp_tran(p: Phaser, mode: int, volts: float, single: bool, freq: float, amp: float):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        r = subprocess.run([str(TOOL), "--model", p.id, "tran", "single" if single else "line", str(FS), str(mode),
                            str(volts), str(freq), str(amp), str(SECS), str(path), "nocomp"],
                           check=True, capture_output=True, text=True)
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


# (label, mode, control V, single coil, Hz, input V peak)
TRANSIENT = {
    "phase90": [
        ("script, quiet", 0, 2.6, False, 220, 0.01),
        ("script", 0, 2.6, False, 220, 0.3),
        ("script, 1 kHz", 0, 2.6, False, 1000, 0.3),
        ("script, hot", 0, 2.6, False, 220, 1.5),
        ("script, pinched", 0, 2.45, False, 220, 0.3),
        ("script, top", 0, 2.8, False, 220, 0.3),
        ("block", 1, 2.6, False, 220, 0.3),
        ("block, 1 kHz", 1, 2.6, False, 1000, 0.3),
        ("block, hot", 1, 2.7, False, 1000, 1.5),
        ("single coil", 0, 2.6, True, 220, 0.3),
    ],
    "phase45": [
        ("quiet", 0, 1.6, False, 220, 0.01),
        ("mid", 0, 1.6, False, 220, 0.3),
        ("mid, 1 kHz", 0, 1.6, False, 1000, 0.3),
        ("hot", 0, 1.6, False, 220, 1.5),
        ("pinched", 0, 1.45, False, 220, 0.3),
        ("top", 0, 1.9, False, 220, 0.3),
        ("top, hot 1 kHz", 0, 1.9, False, 1000, 1.5),
        ("single coil", 0, 1.6, True, 220, 0.3),
    ],
}


def check_transients(p: Phaser) -> tuple[list[str], float]:
    lines = [f"  transient, sine from the DC operating point, {SECS * 1e3:.0f} ms, compared over the last "
             f"{WINDOW * 1e3:.0f} ms",
             f"    {'case':<16} {'mode':>4} {'ctl V':>6} {'Hz':>5} {'in Vpk':>7} {'out Vpk':>8} {'rms err':>8}   "
             "harmonics H1..H5 dBV: DSP / SPICE   (Newton)"]
    cases = TRANSIENT[p.id]
    cols = (len(cases) + 1) // 2
    fig, axes = plt.subplots(2, cols, figsize=(4.5 * cols, 7.5))
    worst = 0.0
    for ax, (label, mode, volts, single, freq, amp) in zip(axes.flat, cases):
        td, yd, newton = dsp_tran(p, mode, volts, single, freq, amp)
        ts, ys = spice_tran(p, mode, volts, single, freq, amp)
        ysi = np.interp(td, ts, ys)
        win = td > SECS - WINDOW
        ac = ysi[win] - ysi[win].mean()
        err = np.sqrt(np.mean((yd[win] - ysi[win]) ** 2)) / np.sqrt(np.mean(ac ** 2))
        worst = max(worst, err)
        hd, hs = harmonics(yd[win], freq), harmonics(ysi[win], freq)
        hstr = " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs))
        lines.append(f"    {label:<16} {mode:>4} {volts:>6.2f} {freq:>5.0f} {amp:>7.3f} {np.max(np.abs(ysi[win])):>8.3f} "
                     f"{100 * err:>7.2f}%   {hstr}   ({newton.split(': ')[-1]})")
        show = td > SECS - 3.0 / freq
        ax.plot(td[show] * 1e3, ysi[show], color="0.6", lw=3, label="SPICE")
        ax.plot(td[show] * 1e3, yd[show], color="C3", lw=1, label="DSP")
        ax.set_title(f"{label}: {amp} Vpk, {freq} Hz", fontsize=9)
        ax.set_xlabel("ms")
        ax.grid(alpha=0.3)
    axes.flat[0].set_ylabel("V out")
    axes.flat[0].legend()
    fig.tight_layout()
    fig.savefig(out_dir(p) / "dsp_vs_spice_transient.png", dpi=100)
    plt.close(fig)
    return lines, worst


# ---- LFO

def lfo_stats(t: np.ndarray, c: np.ndarray) -> tuple[float, float, float]:
    """Rate (Hz) from upward crossings of the middle after the first two, and the range."""
    half = t > t[-1] / 2
    lo, hi = c[half].min(), c[half].max()
    mid = (lo + hi) / 2
    ups = t[1:][(c[:-1] < mid) & (c[1:] >= mid)]
    rate = (len(ups) - 3) / (ups[-1] - ups[2]) if len(ups) >= 4 else float("nan")
    return rate, lo, hi


def spice_lfo(p: Phaser, speed: float, secs: float):
    step = 1.0 / FS
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "l.txt"
        d = run_spice(header(p) + f"""Vkick kick 0 PWL(0 0 1u 1 10u 1 11u 0)
X1 {' '.join(p.controls)} vcc kick {p.id}_lfo params: Speed={speed}
{{tol}}.control
tran {step * 4} {secs} 0 {step}
wrdata {data} v({p.controls[0]})
.endc
.end
""", data, f"{p.id} lfo {speed}")
    return d[:, 0], d[:, 1]


def dsp_lfo(p: Phaser, rotation: float, secs: float):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "l.csv"
        subprocess.run([str(TOOL), "--model", p.id, "lfo", str(FS), str(rotation), str(secs), str(path)],
                       check=True, capture_output=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 1]


def check_lfo(p: Phaser) -> tuple[list[str], float]:
    lines = ["  lfo: rate and control range from its start (SPEED rotation; DSP / SPICE)"]
    worst = 0.0
    for rotation, secs in ((0.25, 16.0), (0.5, 6.0), (1.0, 1.5)):
        speed = taper(rotation, p.speed_taper)
        rd, lod, hid = lfo_stats(*dsp_lfo(p, rotation, secs))
        rs, los, his = lfo_stats(*spice_lfo(p, speed, secs))
        err = abs(rd / rs - 1)
        worst = max(worst, err)
        lines.append(f"    speed {rotation:.2f}: {rd:.3f} / {rs:.3f} Hz ({100 * err:.2f}%), "
                     f"control {lod:.4f} .. {hid:.4f} / {los:.4f} .. {his:.4f} V")
    return lines, worst


def validate(p: Phaser) -> str:
    lines = [f"{p.name}: engine vs SPICE (same transistor and JFET models), at {FS / 1e3:.0f} kHz"]
    r, rw = check_responses(p)
    t, tw = check_transients(p)
    l, lw = check_lfo(p)
    lines += r + t + l
    lines.append(f"  worst: response {rw:.3f} dB, transient {100 * tw:.2f}% of the SPICE output's AC rms, "
                 f"LFO rate {100 * lw:.2f}%")
    return "\n".join(lines)


if __name__ == "__main__":
    unknown = [a for a in sys.argv[1:] if a not in PHASERS]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(PHASERS)}")
    for ph in [PHASERS[a] for a in sys.argv[1:]] or PHASERS.values():
        text = validate(ph)
        print(text)
        (out_dir(ph) / "validation.txt").write_text(text + "\n")
