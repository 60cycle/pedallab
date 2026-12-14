"""SPICE reference sweep of the wah models (ground truth for the DSP engine).

Runs ngspice AC analyses across the pot for each source variant of a model and
writes CSVs and plots to reference/out/<id>/.

    uv run reference/run_sweep.py            # every model in wahs.py
    uv run reference/run_sweep.py gcb95      # just these
"""

from __future__ import annotations

import csv
import subprocess
import sys
import tempfile
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from wahs import POTS, WAHS, Wah, variants

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SPICE = ROOT / "spice"
CORE_SPICE = REPO / "core" / "spice"  # transistor models shared by every pedal
OUT = ROOT / "out"
NGSPICE = subprocess.run(
    [str(REPO / "tools" / "get-ngspice.sh")], check=True, capture_output=True, text=True
).stdout.strip()


def out_dir(wah: Wah) -> Path:
    d = OUT / wah.id
    d.mkdir(parents=True, exist_ok=True)
    return d


def netlist(wah: Wah, pot: float, source: str, buffered: bool, *, transistors: str = "transistors.lib",
            params: dict[str, float] | None = None, analysis: str = "ac dec 200 20 20k\nwrdata {out} v(out)",
            sig: str = "AC 1", options: str = "") -> str:
    core_in = "bin" if buffered else "in"
    buf = f"Xbuf in bin vcc {wah.buffer}\n" if buffered else ""
    extra = "".join(f".param {k}={v}\n" for k, v in (params or {}).items())
    return f"""* {wah.name} reference
.include {CORE_SPICE / transistors}
.include {CORE_SPICE / 'opamps.lib'}
.include {SPICE / wah.lib}
{extra}Vcc vcc 0 DC {wah.vcc}
Vsig src 0 DC 0 {sig}
{source}
{buf}Xwah {core_in} out vcc {wah.id} params: Pot={pot}
Rload out 0 1Meg
{options}.control
{analysis}
.endc
.end
"""


def run(wah: Wah, pot: float, source: str, buffered: bool, **kw) -> tuple[np.ndarray, np.ndarray]:
    """AC response at one pot position: frequencies and gain in dB."""
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "ac.txt"
        cir = Path(tmp) / "wah.cir"
        cir.write_text(netlist(wah, pot, source, buffered, **kw).replace("{out}", str(data)))
        subprocess.run([NGSPICE, "-b", str(cir)], check=True, capture_output=True)
        f, re, im = np.loadtxt(data, usecols=(0, 1, 2), unpack=True)
    return f, 20 * np.log10(np.hypot(re, im))


def bias_point(wah: Wah) -> str:
    with tempfile.TemporaryDirectory() as tmp:
        cir = Path(tmp) / "op.cir"
        source, buffered = variants(wah)["line"]
        cir.write_text(netlist(wah, 0.5, source, buffered, analysis="op\nprint all"))
        r = subprocess.run([NGSPICE, "-b", str(cir)], check=True, capture_output=True, text=True)
    return "\n".join(l for l in r.stdout.splitlines() if " = " in l)


def metrics(f: np.ndarray, db: np.ndarray) -> tuple[float, float, float]:
    """Peak frequency, peak gain (dB), and Q from the -3 dB bandwidth around the peak."""
    i = int(np.argmax(db))
    target = db[i] - 3
    lo = np.where(db[:i] < target)[0]
    hi = np.where(db[i:] < target)[0]
    if not len(lo) or not len(hi):
        return f[i], db[i], float("nan")
    a, b = lo[-1], i + hi[0]
    f_lo = np.interp(target, [db[a], db[a + 1]], [f[a], f[a + 1]])
    f_hi = np.interp(target, [db[b], db[b - 1]], [f[b], f[b - 1]])
    return f[i], db[i], f[i] / (f_hi - f_lo)


def sweep(wah: Wah) -> None:
    out = out_dir(wah)
    print(f"== {wah.name} ({wah.id})\nBias point (line source, pot at middle):")
    print(bias_point(wah))

    results = {}
    for name, (source, buffered) in variants(wah).items():
        curves = [run(wah, t, source, buffered) for t in POTS]
        results[name] = curves
        with open(out / f"response_{name}.csv", "w", newline="") as fh:
            w = csv.writer(fh)
            w.writerow(["freq_hz"] + [f"pot_{t:.4g}" for t in POTS])
            for k, fr in enumerate(curves[0][0]):
                w.writerow([f"{fr:.3f}"] + [f"{c[1][k]:.4f}" for c in curves])

    with open(out / "metrics.csv", "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["variant", "pot", "peak_hz", "peak_db", "q"])
        print(f"\n{'variant':<10}{'pot':>8}{'peak Hz':>10}{'peak dB':>9}{'Q':>7}")
        for name, curves in results.items():
            for t, (f, db) in zip(POTS, curves):
                fp, gp, q = metrics(f, db)
                w.writerow([name, f"{t:.4g}", f"{fp:.1f}", f"{gp:.2f}", f"{q:.2f}"])
                print(f"{name:<10}{t:>8.4g}{fp:>10.0f}{gp:>9.2f}{q:>7.2f}")
    peaks = [round(metrics(f, db)[0]) for f, db in results["line"]]
    print(f"\nWahModel::peakHz for dsp/models: {{{', '.join(map(str, peaks))}}}")

    cmap = plt.get_cmap("viridis")

    # 1. Family of curves per variant.
    fig, axes = plt.subplots(1, len(results), figsize=(5.5 * len(results), 5), sharey=True)
    for ax, (name, curves) in zip(np.atleast_1d(axes), results.items()):
        for k, (f, db) in enumerate(curves):
            ax.semilogx(f, db, color=cmap(k / (len(curves) - 1)), lw=1.2)
        ax.set_title(f"{wah.name}, {name}")
        ax.set_xlabel("Hz")
        ax.grid(True, which="both", alpha=0.3)
        ax.set_xlim(20, 20e3)
    axes[0].set_ylabel("gain, dB (colour = pot position, yellow = 1)")
    axes[0].set_ylim(-40, 30)
    fig.tight_layout()
    fig.savefig(out / "responses.png", dpi=120)
    plt.close(fig)

    # 2. Peak frequency, gain and Q across the pot.
    fig, axes = plt.subplots(1, 3, figsize=(16, 4.5))
    for name, curves in results.items():
        m = np.array([metrics(f, db) for f, db in curves])
        for ax, col in zip(axes, m.T):
            ax.semilogx(POTS, col, "o-", label=name, ms=4)
    for ax, title in zip(axes, ["peak frequency (Hz)", "peak gain (dB)", "Q"]):
        ax.set_title(title)
        ax.set_xlabel("pot position t")
        ax.grid(True, which="both", alpha=0.3)
    axes[0].set_yscale("log")
    axes[0].legend()
    fig.tight_layout()
    fig.savefig(out / "sweep_metrics.png", dpi=120)
    plt.close(fig)

    # 3. How much the transistors' current gain matters.
    if wah.hfe_param:
        source, buffered = variants(wah)["line"]
        fig, ax = plt.subplots(figsize=(8, 5))
        for scale, ls in [(0.4, ":"), (1.0, "-"), (1.4, "--")]:
            bf = round(wah.hfe_nominal * scale)
            for t, c in [(1.0, "C0"), (0.1, "C1"), (0.003, "C2")]:
                f, db = run(wah, t, source, buffered, params={wah.hfe_param: bf})
                ax.semilogx(f, db, ls, color=c, label=f"hFE {bf}, pot {t:g}")
        ax.set_title(f"{wah.name}: sensitivity to transistor current gain (line source)")
        ax.set_xlabel("Hz")
        ax.set_ylabel("dB")
        ax.set_ylim(-30, 30)
        ax.grid(True, which="both", alpha=0.3)
        ax.legend(fontsize=7, ncol=3)
        fig.tight_layout()
        fig.savefig(out / "hfe_sensitivity.png", dpi=120)
        plt.close(fig)
    print(f"Wrote CSVs and plots to {out}\n")


def selected(args: list[str]) -> list[Wah]:
    unknown = [a for a in args if a not in WAHS]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(WAHS)}")
    return [WAHS[a] for a in args] if args else list(WAHS.values())


if __name__ == "__main__":
    for wah in selected(sys.argv[1:]):
        sweep(wah)
