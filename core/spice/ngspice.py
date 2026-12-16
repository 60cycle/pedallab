"""ngspice for the labs' reference scripts (plugins/*/reference): found when first needed, a deck
run until it gives a result to trust, and the measurements the engine-vs-SPICE comparisons share.
Each lab keeps its decks, cases and tolerances.

A script finds this module beside the shared SPICE models:

    sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "core" / "spice"))
    import ngspice
"""

from __future__ import annotations

import functools
import subprocess
import tempfile
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[2]
CORE_SPICE = REPO / "core" / "spice"  # the transistor, diode and op-amp models every pedal shares


@functools.cache
def binary() -> str:
    """The ngspice executable, fetched into .tools/ the first time (tools/get-ngspice.sh)."""
    return subprocess.run([str(REPO / "tools" / "get-ngspice.sh")], check=True, capture_output=True,
                          text=True).stdout.strip()


def run(deck: str, what: str, tolerances: tuple[str, ...] = ("",)) -> np.ndarray:
    """What the deck's wrdata wrote, as rows of numbers. In the deck, "{data}" stands for that
    file and "{tol}" for an .options line: each of `tolerances` in turn, until ngspice succeeds.
    A run that needed source stepping does not count: that last resort, a pseudo-transient, can
    stop at the wrong operating point. RuntimeError, naming `what`, if none succeeds."""
    with tempfile.TemporaryDirectory() as tmp:
        data, cir = Path(tmp) / "data.txt", Path(tmp) / "deck.cir"
        for tol in tolerances:
            data.unlink(missing_ok=True)
            cir.write_text(deck.replace("{tol}", tol).replace("{data}", str(data)))
            r = subprocess.run([binary(), "-b", str(cir)], capture_output=True, text=True)
            if r.returncode == 0 and data.exists() and "source stepping failed" not in r.stdout + r.stderr:
                return np.loadtxt(data)
    raise RuntimeError(f"ngspice failed: {what}")


def out_dir(out: Path, model_id: str) -> Path:
    """out/<model id>/, made if missing."""
    d = out / model_id
    d.mkdir(parents=True, exist_ok=True)
    return d


def rms_error(y: np.ndarray, ref: np.ndarray) -> float:
    """The RMS of y - ref, relative to ref's AC RMS (its mean taken out)."""
    ac = ref - ref.mean()
    return np.sqrt(np.mean((y - ref) ** 2)) / np.sqrt(np.mean(ac ** 2))


def harmonics(y: np.ndarray, freq: float, fs: float, n: int = 5) -> np.ndarray:
    """Levels (dBV) of the fundamental and the next n - 1 harmonics, over the last whole number
    of periods, Hann-windowed, the mean taken out."""
    per = fs / freq
    periods = int(len(y) // per)
    seg = y[-int(round(periods * per)):]
    win = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft((seg - seg.mean()) * win)) / (np.sum(win) / 2)
    bins = [int(round(h * freq * len(seg) / fs)) for h in range(1, n + 1)]
    return 20 * np.log10(np.array([spec[b - 2:b + 3].max() for b in bins]) + 1e-15)
