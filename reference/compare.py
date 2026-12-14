"""Validate the DSP engine (build/tools/wahtool) against ngspice, per wah model.

1. Small-signal frequency response at the 16 SPICE pot positions, for a line
   source and for a single-coil pickup, against SPICE with
   - the engine's own transistor model (Ebers-Moll): measures solver error,
   - the full Gummel-Poon model: measures the model simplification.
2. Large signals (time domain): sine bursts at several levels and pot positions,
   engine vs SPICE (Ebers-Moll), compared sample by sample and by harmonics.

Writes reference/out/<id>/validation.txt and plots.

    uv run reference/compare.py            # every model in wahs.py
    uv run reference/compare.py gcb95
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

import run_sweep as rs
from wahs import POTS, Wah, variants

ROOT = Path(__file__).resolve().parent
TOOL = ROOT.parent / "build" / "tools" / "wahtool"
FS = 96000.0
BAND = (40.0, 12000.0)  # band the errors are reported over


def wahtool(wah: Wah, *args: str) -> None:
    subprocess.run([str(TOOL), "--model", wah.id, *args], check=True, capture_output=True)


def dsp_response(wah: Wah, source: str) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "r.csv"
        wahtool(wah, "response", source, str(FS), str(path), "nocomp")
        data = np.loadtxt(path, delimiter=",", skiprows=1)
    return data[:, 0], data[:, 1:].T


def spice_responses(wah: Wah, variant: str, transistors: str) -> list[tuple[np.ndarray, np.ndarray]]:
    source, buffered = variants(wah)[variant]
    return [rs.run(wah, t, source, buffered, transistors=transistors) for t in POTS]


def small_signal(wah: Wah) -> list[str]:
    lines = [f"{wah.name}: small-signal response, max |error| in dB over 40 Hz..12 kHz (worst pot position):"]
    fig, axes = plt.subplots(2, 2, figsize=(15, 9))
    for row, (src, variant) in enumerate([("line", "line"), ("single", "guitar")]):
        f, dsp = dsp_response(wah, src)
        band = (f >= BAND[0]) & (f <= BAND[1])
        for col, (lib, label) in enumerate([("transistors_em.lib", "SPICE, same transistor model"),
                                             ("transistors.lib", "SPICE, Gummel-Poon model")]):
            ref = spice_responses(wah, variant, lib)
            errs = []
            ax = axes[row, col]
            for k, (fr, db) in enumerate(ref):
                ref_db = np.interp(f, fr, db)
                errs.append(np.max(np.abs(dsp[k][band] - ref_db[band])))
                if k % 3 == 0 or k == len(ref) - 1:
                    ax.semilogx(fr, db, color="0.6", lw=3)
                    ax.semilogx(f, dsp[k], color=plt.get_cmap("viridis")(k / 15), lw=1)
            worst = int(np.argmax(errs))
            lines.append(f"  {src:<7} vs {label:<30}: {max(errs):.3f} dB (pot {POTS[worst]:.4g})")
            ax.set_title(f"{src} source: DSP (colour) vs {label} (grey)")
            ax.set_ylim(-40, 30)
            ax.set_xlim(20, 20e3)
            ax.grid(True, which="both", alpha=0.3)
    fig.tight_layout()
    fig.savefig(rs.out_dir(wah) / "dsp_vs_spice_response.png", dpi=110)
    plt.close(fig)
    return lines


def spice_tran(wah: Wah, pot: float, freq: float, amp: float, secs: float) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "t.txt"
        step = 1.0 / FS / 4
        cir = Path(tmp) / "t.cir"
        source, buffered = variants(wah)["line"]
        # Tight tolerances; if ngspice gives up ("timestep too small", seen once on the Bad
        # Horsie's op-amp nodes at start-up), ten times looser, still far below the errors
        # being measured.
        for tol in (".options reltol=1e-6 abstol=1e-14 vntol=1e-9 method=trap\n",
                    ".options reltol=1e-5 abstol=1e-13 vntol=1e-8 method=trap\n"):
            cir.write_text(rs.netlist(wah, pot, source, buffered, transistors="transistors_em.lib",
                                      analysis=f"tran {step} {secs} 0 {step}\nwrdata {data} v(out)",
                                      sig=f"SIN(0 {amp} {freq})", options=tol))
            if subprocess.run([rs.NGSPICE, "-b", str(cir)], capture_output=True).returncode == 0:
                break
        else:
            raise RuntimeError(f"ngspice transient failed: {wah.id} pot {pot} {freq} Hz {amp} V")
        t, y = np.loadtxt(data, usecols=(0, 1), unpack=True)
    return t, y


def dsp_tran(wah: Wah, pot: float, freq: float, amp: float, secs: float) -> tuple[np.ndarray, np.ndarray]:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        wahtool(wah, "tran", "line", str(FS), str(pot), str(freq), str(amp), str(secs), str(path), "nocomp")
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 2]


def harmonics(y: np.ndarray, freq: float, n: int = 5) -> np.ndarray:
    """Levels (dBV) of the fundamental and harmonics over a whole number of periods."""
    per = int(round(FS / freq))
    periods = len(y) // per
    seg = y[-periods * per:] * np.hanning(periods * per)
    spec = np.abs(np.fft.rfft(seg)) / (np.sum(np.hanning(periods * per)) / 2)
    bins = [int(round(h * freq * periods * per / FS)) for h in range(1, n + 1)]
    return 20 * np.log10(np.array([spec[b - 2:b + 3].max() for b in bins]) + 1e-15)


def large_signal(wah: Wah) -> list[str]:
    lines = ["", "Large signal (sine, line source), engine vs SPICE with the same transistor model:",
             f"  {'pot':>7} {'Hz':>6} {'in Vpk':>7} {'out Vpk':>8} {'rms err':>8}   harmonics H1..H5 dBV: DSP / SPICE"]
    cases = [(0.875, 400, 0.1), (0.875, 400, 1.0), (0.1, 1000, 0.3), (0.1, 1000, 2.0), (0.003, 2000, 1.0)]
    fig, axes = plt.subplots(1, len(cases), figsize=(20, 4))
    secs = 0.3
    for ax, (pot, freq, amp) in zip(axes, cases):
        td, yd = dsp_tran(wah, pot, freq, amp, secs)
        ts, ys = spice_tran(wah, pot, freq, amp, secs)
        ysi = np.interp(td, ts, ys)
        win = td > secs - 0.05
        err = np.sqrt(np.mean((yd[win] - ysi[win]) ** 2)) / np.sqrt(np.mean(ysi[win] ** 2))
        hd, hs = harmonics(yd[win], freq), harmonics(ysi[win], freq)
        hstr = " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs))
        lines.append(f"  {pot:>7.4g} {freq:>6.0f} {amp:>7.2f} {np.max(np.abs(ysi[win])):>8.2f} {100 * err:>7.2f}%   {hstr}")
        show = td > secs - 3.0 / freq
        ax.plot(td[show] * 1e3, ysi[show], color="0.6", lw=3, label="SPICE")
        ax.plot(td[show] * 1e3, yd[show], color="C3", lw=1, label="DSP")
        ax.set_title(f"pot {pot:g}, {freq:.0f} Hz, {amp} Vpk in")
        ax.set_xlabel("ms")
        ax.grid(alpha=0.3)
    axes[0].set_ylabel("V out")
    axes[0].legend()
    fig.tight_layout()
    fig.savefig(rs.out_dir(wah) / "dsp_vs_spice_transient.png", dpi=110)
    plt.close(fig)
    return lines


if __name__ == "__main__":
    for wah in rs.selected(sys.argv[1:]):
        text = "\n".join(small_signal(wah) + large_signal(wah))
        print(text)
        (rs.out_dir(wah) / "validation.txt").write_text(text + "\n")
