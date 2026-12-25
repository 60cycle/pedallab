"""Validate the reverb engine (build/tools/reverbtool) against ngspice, per model.

The circuit alone, as reverbtool tran runs it: the pan's coils in it, its springs still. A sine
from the DC operating point; engine vs SPICE with the same tube models, compared sample by sample
at the output and in the current into the pan's input coil (what the springs get), and by
harmonics at the end. The way back from the springs is a sine induced in the pan's output coil.

Writes reference/out/<id>/validation.txt and dsp_vs_spice_transient.png.

    uv run --with numpy --with matplotlib plugins/reverblab/reference/compare.py      # every model
    uv run --with numpy --with matplotlib plugins/reverblab/reference/compare.py reverb6g15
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
from reverbs import REVERBS, Reverb

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SPICE = ROOT / "spice"
OUT = ROOT / "out"
TOOL = Path(os.environ.get("REVERBTOOL", REPO / "build" / "tools" / "reverbtool"))
FS = 96000.0
SECS = 0.3
WINDOW = 0.05  # the end: the last 50 ms
# rshunt: the engine's own 1e-12 S from every node to ground, for the nodes only capacitors hold
TOLERANCES = (".options reltol=1e-5 abstol=1e-13 vntol=1e-8 method=trap rshunt=1e12\n",
              ".options reltol=1e-5 abstol=1e-12 vntol=1e-7 method=trap rshunt=1e12\n",
              ".options reltol=1e-4 abstol=1e-12 vntol=1e-6 method=trap rshunt=1e12\n")
# Typical passive single-coil pickup (core/dsp/Source.cpp, Source::SingleCoil), full volume.
GUITAR = "Rpu src p1 6k\nLpu p1 in 2.5\nCpu in 0 400p"
LINE = "Rs src in 1"
CABLE = "100p"  # the pan's output lead (dsp/Reverb.cpp)


def spice_tran(r: Reverb, case: tuple) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    label, pots, guitar, freq, amp, emf, emf_hz = case
    params = " ".join(f"{k}={t}" for k, t in zip(r.knobs, pots))
    step = 1.0 / FS / 4
    includes = "\n".join(f".include {SPICE / lib}" for lib in r.libs)
    two_pi = "2 * 3.141592653589793"
    d = ngspice.run(f"""* {r.name}
.include {ngspice.CORE_SPICE / 'tubes.lib'}
.include {ngspice.CORE_SPICE / 'transistors_em.lib'}
.include {ngspice.CORE_SPICE / 'opamps.lib'}
{includes}
Vcc vcc 0 DC {r.vcc}
Bsig src 0 V = {amp} * sin({two_pi} * {freq} * time)
{GUITAR if guitar else LINE}
Xrev in out vcc send ret {r.id} params: {params}
Rload out 0 1Meg
* the pan's coils: the input coil's current is read in Vsend
Rci send ci {r.input.ohms}
Lci ci cis {r.input.henries}
Vsend cis 0 0
Bemf emf 0 V = {emf} * sin({two_pi} * {emf_hz} * time)
Rco emf co {r.output.ohms}
Lco co ret {r.output.henries}
Ccable ret 0 {CABLE}
{{tol}}.control
tran {step} {SECS} 0 {step}
wrdata {{data}} v(out) i(Vsend)
.endc
.end
""", f"{r.id} transient {label}", TOLERANCES)
    return d[:, 0], d[:, 1], d[:, 3]


def dsp_tran(r: Reverb, case: tuple) -> tuple[np.ndarray, np.ndarray, np.ndarray, str]:
    label, pots, guitar, freq, amp, emf, emf_hz = case
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.csv"
        run = subprocess.run([str(TOOL), "--model", r.id, "tran", "single" if guitar else "line", str(FS),
                              ",".join(map(str, pots)), str(freq), str(amp), str(SECS), str(path), "emf", str(emf),
                              str(emf_hz), "nocomp"], check=True, capture_output=True, text=True)
        d = np.loadtxt(path, delimiter=",", skiprows=1)
    return d[:, 0], d[:, 2], d[:, 3], run.stdout.strip()


# (label, pots in knob order, through a single coil, Hz, input V peak, V peak induced in the output coil, Hz)
TUBE_UNIT = [
    ("quiet", [0.5, 0.5, 0.5], False, 1000, 0.01, 0.0, 0),
    ("50 mV", [0.5, 0.5, 0.5], False, 1000, 0.07, 0.0, 0),
    ("dwell 1", [1.0, 0.5, 0.5], False, 220, 0.1, 0.0, 0),
    ("dwell 1, hot", [1.0, 0.5, 0.5], False, 220, 1.0, 0.0, 0),
    ("bass", [0.7, 0.5, 0.5], False, 82, 0.2, 0.0, 0),
    ("5 kHz", [0.7, 0.5, 0.5], False, 5000, 0.1, 0.0, 0),
    ("dry alone", [0.5, 0.0, 0.5], False, 440, 0.3, 0.0, 0),
    ("springs back", [0.5, 1.0, 0.5], False, 1000, 0.0, 0.008, 1000),
    ("springs, dark", [0.5, 1.0, 0.0], False, 1000, 0.0, 0.008, 3000),
    ("springs, bright", [0.5, 0.7, 1.0], False, 1000, 0.0, 0.008, 3000),
    ("springs, hot", [0.5, 1.0, 0.5], False, 1000, 0.0, 0.1, 400),
    ("both", [0.8, 0.5, 0.5], False, 330, 0.1, 0.01, 1700),
    ("single coil", [0.7, 0.5, 0.5], True, 220, 0.1, 0.0, 0),
]
CASES = {
    "reverb6g15": TUBE_UNIT,
    "princeton": [
        ("quiet", [0.4], False, 1000, 0.005, 0.0, 0),
        ("30 mV", [0.4], False, 1000, 0.042, 0.0, 0),
        ("0.1 V", [0.4], False, 220, 0.1, 0.0, 0),
        ("hot", [0.4], False, 220, 0.5, 0.0, 0),
        ("bass", [0.4], False, 82, 0.1, 0.0, 0),
        ("5 kHz", [0.4], False, 5000, 0.05, 0.0, 0),
        ("reverb 0", [0.0], False, 440, 0.1, 0.0, 0),
        ("springs back", [0.4], False, 1000, 0.0, 0.008, 1000),
        ("springs, full", [1.0], False, 1000, 0.0, 0.008, 3000),
        ("springs, hot", [1.0], False, 1000, 0.0, 0.1, 400),
        ("both", [0.7], False, 330, 0.05, 0.01, 1700),
        ("single coil", [0.4], True, 220, 0.1, 0.0, 0),
    ],
}


def run_case(r: Reverb, case: tuple) -> dict:
    td, yd, id_, newton = dsp_tran(r, case)
    ts, ys, is_ = spice_tran(r, case)
    return {"case": case, "t": td, "dsp": yd, "spice": np.interp(td, ts, ys), "send": id_,
            "send_spice": np.interp(td, ts, is_), "newton": newton.split(": ")[-1]}


def validate(r: Reverb, results: list[dict]) -> str:
    lines = [f"{r.name}: engine vs SPICE (same tube models), the circuit alone with the pan's coils, a sine from "
             f"rest, {SECS * 1e3:.0f} ms at {FS / 1e3:.0f} kHz; 'out' the output over the whole run, 'send' the "
             "current into the pan's input coil, both as RMS error against SPICE's AC RMS",
             f"  {'case':<16} {'pots':<12} {'Hz':>5} {'in Vpk':>7} {'emf Vpk':>8} {'out Vpk':>8} {'send mA':>8} "
             f"{'out':>7} {'send':>7}   harmonics H1..H5 dBV at the end: DSP / SPICE   (Newton)"]
    cols = (len(results) + 2) // 3
    fig, axes = plt.subplots(3, cols, figsize=(5 * cols, 11))
    worst = 0.0
    for ax, res in zip(axes.flat, results):
        label, pots, guitar, freq, amp, emf, emf_hz = res["case"]
        t, yd, ys = res["t"], res["dsp"], res["spice"]
        end = t > SECS - WINDOW
        out = ngspice.rms_error(yd, ys)
        peak_ma = 1e3 * float(np.max(np.abs(res["send_spice"][end])))
        # a coil with nothing driven into it carries no current to compare
        send = ngspice.rms_error(res["send"], res["send_spice"]) if amp > 0 else float("nan")
        worst = max(worst, out, 0.0 if np.isnan(send) else send)
        f0 = freq if amp > 0 else emf_hz
        hd, hs = ngspice.harmonics(yd[end], f0, FS), ngspice.harmonics(ys[end], f0, FS)
        lines.append(f"  {label:<16} {','.join(f'{p:g}' for p in pots):<12} {f0:>5.0f} {amp:>7g} {emf:>8g} "
                     f"{np.max(np.abs(ys[end] - ys[end].mean())):>8.4f} {peak_ma:>8.2f} {100 * out:>6.2f}% "
                     + (f"{100 * send:>6.2f}%" if amp > 0 else f"{'-':>7}") + "   "
                     + " ".join(f"{a:6.1f}/{b:6.1f}" for a, b in zip(hd, hs)) + f"   ({res['newton']})")
        ax.plot(t * 1e3, ys, color="0.6", lw=2, label="SPICE")
        ax.plot(t * 1e3, yd, color="C0", lw=0.6, label="DSP")
        ax.set_title(f"{label}: {amp:g} Vpk, {f0} Hz", fontsize=9)
        ax.set_xlabel("ms")
        ax.grid(alpha=0.3)
    axes.flat[0].set_ylabel("V out")
    axes.flat[0].legend()
    fig.tight_layout()
    fig.savefig(ngspice.out_dir(OUT, r.id) / "dsp_vs_spice_transient.png", dpi=80)
    plt.close(fig)
    lines.append(f"  worst: {100 * worst:.2f}% of SPICE's AC rms")
    return "\n".join(lines)


if __name__ == "__main__":
    unknown = [a for a in sys.argv[1:] if a not in REVERBS]
    if unknown:
        sys.exit(f"unknown model(s) {', '.join(unknown)}; known: {', '.join(REVERBS)}")
    chosen = [REVERBS[a] for a in sys.argv[1:]] or list(REVERBS.values())
    ngspice.binary()  # fetched once, before the threads
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        jobs = {r.id: [pool.submit(run_case, r, case) for case in CASES[r.id]] for r in chosen}
        for r in chosen:
            text = validate(r, [j.result() for j in jobs[r.id]])
            print(text)
            (ngspice.out_dir(OUT, r.id) / "validation.txt").write_text(text + "\n")
