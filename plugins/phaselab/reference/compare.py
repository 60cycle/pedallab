"""Validate the phaser engine (build/tools/phasetool) against ngspice, per phaser model.

Three checks, engine vs SPICE with the same transistor and JFET models:

- response: the small-signal frequency response with the sweep stopped at several points (the
  controls held at DC voltages, the photocells at resistances, or the OTAs' bias current), per
  Mode position: the notches and the gain around them.
- transient: sine bursts from the DC operating point at several levels, sweep points and
  modes, compared sample by sample and by harmonics (the JFETs' and transistors' distortion,
  the op-amps' clipping).
- lfo: the LFO alone, at several SPEED (and DEPTH, or Mode) settings: its rate and the
  control's range, the lamp's current and the photocells' ranges, or the bias current's.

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


def header(p: Phaser, lfo: bool = False) -> str:
    return (f"* {p.name}\n.include {CORE_SPICE / 'transistors_em.lib'}\n.include {CORE_SPICE / 'opamps.lib'}\n"
            f".include {SPICE / p.lib}\nVcc vcc 0 DC {p.lfo_supply if lfo else p.vcc}\n")


# Where the sweep is held: the controls' volts, the photocells' ohms (one for all, or a tuple), or
# the OTAs' bias current (amps, all of them).
Held = float | tuple[float, ...]


def held_arg(held: Held) -> str:
    """As phasetool takes it."""
    return ",".join(f"{v:g}" for v in held) if isinstance(held, tuple) else f"{held:g}"


def held_label(p: Phaser, held: Held) -> str:
    if p.bias:
        return f"bias {held * 1e6:.0f} uA"
    if p.led:
        return f"cell {held:g} ohm"
    return f"LDRs {held_arg(held)} ohm" if p.cells else f"control {held:.2f} V"


def knob_args(p: Phaser) -> list[str]:
    """phasetool's --knobs, where a knob is in the audio path (DEPTH at p.audio_depth)."""
    return ["--knobs", f"0.5,{p.audio_depth}"] if p.audio_depth >= 0 else []


def audio(p: Phaser, mode: int, held: Held) -> str:
    """The audio path, X1 from in to out, its sweep held."""
    if p.bias:
        return f"Ibus 0 bus DC {held}\nX1 in out vcc bus {p.id} params: Mode={mode}"
    if p.cells:
        ohms = held if isinstance(held, tuple) else (held,) * p.cells
        depth = f" Depth={taper(p.audio_depth, p.depth_taper)}" if p.audio_depth >= 0 else ""
        return (f"X1 in out vcc {p.id} params: Mode={mode}{depth} "
                + " ".join(f"L{k + 1}={r:g}" for k, r in enumerate(ohms)))
    sources = "\n".join(f"V{c} {c} 0 DC {held}" for c in p.controls)
    return f"{sources}\nX1 in out vcc {' '.join(p.controls)} {p.id} params: Mode={mode}"


# ---- response

def spice_response(p: Phaser, mode: int, held: Held) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "r.txt"
        d = run_spice(header(p) + f"""Vsig in 0 DC 0 AC 1
{audio(p, mode, held)}
Rload out 0 1Meg
{{tol}}.control
ac dec 96 20 20k
wrdata {data} vdb(out)
.endc
.end
""", data, f"{p.id} ac {mode} {held_arg(held)}")
    return d[:, 0], d[:, 1]


def dsp_response(p: Phaser, mode: int, held: Held) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "r.csv"
        subprocess.run([str(TOOL), "--model", p.id, *knob_args(p), "response", str(FS), str(mode), held_arg(held),
                        str(path)], check=True, capture_output=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 1]


def notches(f: np.ndarray, db: np.ndarray) -> list[float]:
    k = np.where((db[1:-1] < db[:-2]) & (db[1:-1] < db[2:]) & (db[1:-1] < -6))[0] + 1
    return [float(f[i]) for i in k]


# Where the response checks hold the sweep: the bottom of the sweep (pinch-off), its middle, its
# top, and past it (the models' default trims sweep the gates over about 2.5 .. 2.8 V on the
# Phase 90, 1.5 .. 1.9 V on the Phase 45); the Uni-Vibe's LDRs over their range, all alike and
# once as the lamp leaves them (LDR1 the least sensitive); the Small Stone's bias over its sweep
# (about 75 .. 590 uA, with COLOR 50 .. 880); the Tremulator's cell from brighter than the LED
# makes it to dark, DEPTH at 7 (compare.py's knob_args).
RESPONSE = {"phase90": [2.45, 2.55, 2.65, 2.8, 3.0], "phase45": [1.45, 1.55, 1.65, 1.8, 2.0],
            "univibe": [10e3, (30e3, 15e3, 16e3, 12e3), 100e3, 300e3, 1e6, 3e6],
            "smallstone": [30e-6, 80e-6, 200e-6, 400e-6, 600e-6, 900e-6],
            "tremulator": [300.0, 3e3, 10e3, 30e3, 100e3, 1e6, 30e6]}


def check_responses(p: Phaser) -> tuple[list[str], float]:
    lines = [f"  response, line source, controls held; gain error where SPICE is above -20 dB, 30 Hz .. 10 kHz"]
    if not p.led:  # a tremolo has no notches
        lines += ["  (a notch above 5 kHz sits lower in the engine, by the trapezoidal rule's frequency warping at",
                  "  96 kHz: 1 % at 5 kHz, 3 % at 8 kHz, a quarter of that at 192 kHz; the error is where the gain",
                  "  is steepest, on its slopes)"]
    fig, axes = plt.subplots(1, p.modes, figsize=(7 * p.modes, 5), squeeze=False)
    worst = 0.0
    for ax, mode in zip(axes.flat, range(p.modes)):
        for i, held in enumerate(RESPONSE[p.id]):
            fs_, ds = spice_response(p, mode, held)
            fd, dd = dsp_response(p, mode, held)
            di = np.interp(fs_, fd, dd)
            band = (fs_ >= 30) & (fs_ <= 10e3) & (ds > -20)
            err = float(np.max(np.abs(di[band] - ds[band])))
            worst = max(worst, err)
            ns, nd = notches(fs_, ds), notches(fd, dd)
            pairs = "  ".join(f"{a:.0f}/{b:.0f}" for a, b in zip(nd, ns))
            notched = f"; notches Hz DSP/SPICE  {pairs}" if pairs else ""
            lines.append(f"    mode {mode}, {held_label(p, held)}: max error {err:.3f} dB{notched}")
            ax.semilogx(fs_, ds, color="0.6", lw=3, label="SPICE" if i == 0 else None)
            ax.semilogx(fd, dd, color=f"C{i}", lw=1, label=f"DSP, {held_label(p, held)}")
        ax.set_title(f"{p.name}{f', mode {mode}' if p.modes > 1 else ''}: response, sweep held")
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

def spice_tran(p: Phaser, mode: int, held: Held, single: bool, freq: float, amp: float):
    step = 1.0 / FS / 4
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "t.txt"
        d = run_spice(header(p) + f"""Vsig src 0 DC 0 SIN(0 {amp} {freq})
{GUITAR if single else LINE}
{audio(p, mode, held)}
Rload out 0 1Meg
{{tol}}.control
tran {step} {SECS} 0 {step}
wrdata {data} v(out)
.endc
.end
""", data, f"{p.id} tran {mode} {held_arg(held)} {freq} {amp}")
    return d[:, 0], d[:, 1]


def dsp_tran(p: Phaser, mode: int, held: Held, single: bool, freq: float, amp: float):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        r = subprocess.run([str(TOOL), "--model", p.id, *knob_args(p), "tran", "single" if single else "line", str(FS),
                            str(mode),
                            held_arg(held), str(freq), str(amp), str(SECS), str(path), "nocomp"],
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


# (label, mode, the sweep held (control V, or LDR ohms), single coil, Hz, input V peak)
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
    "smallstone": [
        ("quiet", 0, 200e-6, False, 220, 0.01),
        ("mid", 0, 200e-6, False, 220, 0.3),
        ("mid, 1 kHz", 0, 200e-6, False, 1000, 0.3),
        ("hot", 0, 200e-6, False, 220, 1.5),
        ("low", 0, 80e-6, False, 220, 0.3),
        ("high, 1 kHz", 0, 600e-6, False, 1000, 0.3),
        ("color", 1, 200e-6, False, 220, 0.3),
        ("color, 1 kHz", 1, 400e-6, False, 1000, 0.3),
        ("color, hot", 1, 200e-6, False, 1000, 1.5),
        ("single coil", 0, 200e-6, True, 220, 0.3),
    ],
    "tremulator": [
        ("quiet", 0, 10e3, False, 220, 0.01),
        ("mid", 0, 10e3, False, 220, 0.3),
        ("mid, 1 kHz", 0, 10e3, False, 1000, 0.3),
        ("bright cell", 0, 1e3, False, 220, 0.3),
        ("dark cell", 0, 1e6, False, 1000, 0.3),
        ("hot", 0, 10e3, False, 220, 1.5),
        ("clipping", 0, 10e3, False, 1000, 2.5),
        ("single coil", 0, 10e3, True, 220, 0.3),
    ],
    "univibe": [
        ("chorus, quiet", 0, 100e3, False, 220, 0.01),
        ("chorus", 0, 100e3, False, 220, 0.3),
        ("chorus, 1 kHz", 0, 30e3, False, 1000, 0.3),
        ("chorus, hot", 0, 100e3, False, 220, 1.5),
        ("chorus, bright", 0, (20e3, 9e3, 10e3, 7e3), False, 220, 0.3),
        ("vibrato", 1, 100e3, False, 220, 0.3),
        ("vibrato, dark", 1, 2e6, False, 220, 0.3),
        ("vibrato, hot", 1, 30e3, False, 1000, 1.5),
        ("single coil", 0, 100e3, True, 220, 0.3),
    ],
}


def check_transients(p: Phaser) -> tuple[list[str], float]:
    lines = [f"  transient, sine from the DC operating point, {SECS * 1e3:.0f} ms, compared over the last "
             f"{WINDOW * 1e3:.0f} ms",
             f"    {'case':<16} {'mode':>4} {'held':>6} {'Hz':>5} {'in Vpk':>7} {'out Vpk':>8} {'rms err':>8}   "
             "harmonics H1..H5 dBV: DSP / SPICE   (Newton)"]
    cases = TRANSIENT[p.id]
    cols = (len(cases) + 1) // 2
    fig, axes = plt.subplots(2, cols, figsize=(4.5 * cols, 7.5))
    worst = 0.0
    for ax, (label, mode, held, single, freq, amp) in zip(axes.flat, cases):
        td, yd, newton = dsp_tran(p, mode, held, single, freq, amp)
        ts, ys = spice_tran(p, mode, held, single, freq, amp)
        ysi = np.interp(td, ts, ys)
        win = td > SECS - WINDOW
        ac = ysi[win] - ysi[win].mean()
        err = np.sqrt(np.mean((yd[win] - ysi[win]) ** 2)) / np.sqrt(np.mean(ac ** 2))
        worst = max(worst, err)
        hd, hs = harmonics(yd[win], freq), harmonics(ysi[win], freq)
        hstr = " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs))
        if p.bias:
            shown = f"{held * 1e6:>4.0f}uA"
        elif p.cells:
            shown = f"{(held[0] if isinstance(held, tuple) else held) / 1e3:>5.0f}k"
        else:
            shown = f"{held:>6.2f}"
        lines.append(f"    {label:<16} {mode:>4} {shown} {freq:>5.0f} {amp:>7.3f} {np.max(np.abs(ysi[win])):>8.3f} "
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


# The LFO's output over time: t, what the sweep follows (the control, or the log of LDR1's
# conductance or of the bias current), then for a lamp-lit model the lamp's current (mA) and each
# LDR's resistance.
def spice_lfo(p: Phaser, speed: float, depth: float, secs: float, mode: int) -> tuple[np.ndarray, np.ndarray]:
    step = 1.0 / FS
    if p.bias:
        x = f"""X1 bus vcc kick {p.id}_lfo params: Speed={speed} Mode={mode}
Vsense bus pins 0
X2 pins {p.id}_pins"""
        vectors = "i(vsense)"
    elif p.cells:
        gs = [f"g{k + 1}" for k in range(p.cells)]
        x = f"""X1 vcc kick lampk {p.id}_lfo params: Speed={speed} Depth={depth}
X2 lampk {' '.join(gs)} {p.id}_ldrs"""
        vectors = f"v(g1) i(v.x1.vlamp) {' '.join(f'v({g})' for g in gs)}"
    else:
        x = f"X1 {' '.join(p.controls)} vcc kick {p.id}_lfo params: Speed={speed}"
        vectors = f"v({p.controls[0]})"
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "l.txt"
        d = run_spice(header(p, lfo=True) + f"""Vkick kick 0 PWL(0 0 1u 1 10u 1 11u 0)
{x}
{{tol}}.control
tran {step * 4} {secs} 0 {step}
wrdata {data} {vectors}
.endc
.end
""", data, f"{p.id} lfo {speed} {depth}")
    t, v = d[:, 0], d[:, 1::2]
    if p.bias:
        v = np.log(np.maximum(v, 1e-12))
    if p.cells:  # conductances in microsiemens
        v = np.column_stack([np.log(v[:, 0] * 1e-6), 1e3 * v[:, 1], 1e6 / v[:, 2:]])
    return t, v


def dsp_lfo(p: Phaser, rotation: float, depth: float, secs: float, mode: int) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "l.csv"
        subprocess.run([str(TOOL), "--model", p.id, "lfo", str(FS), f"{rotation},{depth}", str(secs), str(path),
                        str(mode)], check=True, capture_output=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    cols = [1, 2] + [4 + k for k in range(p.cells)] if p.cells else [1]
    return d[:, 0], d[:, cols]


# (SPEED rotation, DEPTH rotation, seconds from the start, Mode); DEPTH only where there is one,
# Mode where the switch has a pole in the LFO
LFO = {"phase90": [(0.25, 0.5, 16.0, 0), (0.5, 0.5, 6.0, 0), (1.0, 0.5, 1.5, 0)],
       "phase45": [(0.25, 0.5, 16.0, 0), (0.5, 0.5, 6.0, 0), (1.0, 0.5, 1.5, 0)],
       "univibe": [(0.2, 1.0, 16.0, 0), (0.5, 0.7, 8.0, 0), (1.0, 0.4, 6.0, 0)],
       "smallstone": [(0.25, 0.0, 16.0, 0), (0.5, 0.0, 6.0, 0), (1.0, 0.0, 1.5, 0), (0.5, 0.0, 8.0, 1),
                      (1.0, 0.0, 1.5, 1)],
       "tremulator": [(0.0, 0.0, 12.0, 0), (0.5, 0.0, 6.0, 0), (0.75, 0.0, 3.0, 0), (1.0, 0.0, 1.5, 0)]}


def check_lfo(p: Phaser) -> tuple[list[str], float, float]:
    """Lines, the worst rate error and the worst error of the extremes of the LDRs (lamp-lit) or
    of the bias current."""
    what = ("LED current and cell range" if p.led else "lamp current and LDR ranges" if p.cells
            else "bias range" if p.bias else "control range")
    lfo_depth = p.cells and not p.led  # DEPTH in the LFO
    lines = [f"  lfo: rate and {what} from its start, over its second half (SPEED"
             f"{', DEPTH' if lfo_depth else ''} rotation; DSP / SPICE)"]
    worst, worst_ldr = 0.0, 0.0
    for rotation, depth, secs, mode in LFO[p.id]:
        td, vd = dsp_lfo(p, rotation, depth, secs, mode)
        ts, vs = spice_lfo(p, taper(rotation, p.speed_taper), taper(depth, p.depth_taper), secs, mode)
        rd, lod, hid = lfo_stats(td, vd[:, 0])
        rs, los, his = lfo_stats(ts, vs[:, 0])
        err = abs(rd / rs - 1)
        worst = max(worst, err)
        if p.bias:
            worst_ldr = max(worst_ldr, abs(np.exp(lod - los) - 1), abs(np.exp(hid - his) - 1))
            lines.append(f"    speed {rotation:.2f}{', mode 1' if mode else ''}: {rd:.3f} / {rs:.3f} Hz ({100 * err:.2f}%), "
                         f"bias {np.exp(lod) * 1e6:.1f} .. {np.exp(hid) * 1e6:.1f} / "
                         f"{np.exp(los) * 1e6:.1f} .. {np.exp(his) * 1e6:.1f} uA")
            continue
        if not p.cells:
            lines.append(f"    speed {rotation:.2f}: {rd:.3f} / {rs:.3f} Hz ({100 * err:.2f}%), "
                         f"control {lod:.4f} .. {hid:.4f} / {los:.4f} .. {his:.4f} V")
            continue
        hd, hs = td > td[-1] / 2, ts > ts[-1] / 2
        lamp = (f"{'LED' if p.led else 'lamp'} {vd[hd, 1].min():.2f} .. {vd[hd, 1].max():.2f} / "
                f"{vs[hs, 1].min():.2f} .. {vs[hs, 1].max():.2f} mA")
        ldrs = []
        for k in range(p.cells):
            a, b = vd[hd, 2 + k], vs[hs, 2 + k]
            worst_ldr = max(worst_ldr, abs(a.min() / b.min() - 1), abs(a.max() / b.max() - 1))
            name = "cell" if p.led else f"LDR{k + 1}"
            ldrs.append(f"{name} {a.min() / 1e3:.1f}k .. {a.max() / 1e3:.0f}k / {b.min() / 1e3:.1f}k .. {b.max() / 1e3:.0f}k")
        shown = f"speed {rotation:.2f}, depth {depth:.2f}" if lfo_depth else f"speed {rotation:.2f}"
        lines.append(f"    {shown}: {rd:.3f} / {rs:.3f} Hz ({100 * err:.2f}%), {lamp}")
        lines.append(f"      {'; '.join(ldrs)}")
    return lines, worst, worst_ldr


def validate(p: Phaser) -> str:
    models = "op-amp, LED and vactrol models" if p.led else "transistor and JFET models"
    lines = [f"{p.name}: engine vs SPICE (same {models}), at {FS / 1e3:.0f} kHz"]
    r, rw = check_responses(p)
    t, tw = check_transients(p)
    l, lw, ldrw = check_lfo(p)
    lines += r + t + l
    lines.append(f"  worst: response {rw:.3f} dB, transient {100 * tw:.2f}% of the SPICE output's AC rms, "
                 f"LFO rate {100 * lw:.2f}%"
                 + (f", {'cell' if p.led else 'LDR'} extremes {100 * ldrw:.2f}%" if p.cells else "")
                 + (f", bias extremes {100 * ldrw:.2f}%" if p.bias else ""))
    return "\n".join(lines)


if __name__ == "__main__":
    unknown = [a for a in sys.argv[1:] if a not in PHASERS]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(PHASERS)}")
    for ph in [PHASERS[a] for a in sys.argv[1:]] or PHASERS.values():
        text = validate(ph)
        print(text)
        (out_dir(ph) / "validation.txt").write_text(text + "\n")
