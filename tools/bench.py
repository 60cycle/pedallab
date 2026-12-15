#!/usr/bin/env python3
"""CPU benchmark of every model of every lab, with a baseline, a local history and a report.

    tools/bench.py              run (best of 5), print the table, write bench/report.html
    tools/bench.py --record     ... and make the run the baseline (bench/baseline.csv: commit it)
                                and add it to this machine's history (bench/history.csv)
    tools/bench.py --check      Newton iterations and fallbacks against the baseline: exit 1
                                on a rise (one run; the counts are the same on any machine)
    tools/bench.py --open       ... and open the report in the browser
    tools/bench.py --report     no run: write the report from the history only (with --open to show it)

It builds wahtool, fuzztool and phasetool in Release into build/bench (no JUCE), runs their
`bench` command (core/tools/Bench.h), pinned to one core where taskset exists.

Only the baseline is committed: the counts for --check, the same on any machine, and the CPU
use for bench/README.md and its chart (bench/cpu.svg), which it writes for GitHub's readers.
Times compare only with runs on the same machine, so the history of them stays on the machine
that measured them (not tracked, like the report). Standard library only.
"""

import argparse
import csv
import datetime
import json
import platform
import shutil
import subprocess
import sys
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build" / "bench"
BASELINE = ROOT / "bench" / "baseline.csv"
HISTORY = ROOT / "bench" / "history.csv"
REPORT = ROOT / "bench" / "report.html"
TEMPLATE = Path(__file__).resolve().parent / "bench-report.html"
SUMMARY = ROOT / "bench" / "README.md"
LABS = [("wahlab", "wahtool"), ("fuzzlab", "fuzztool"), ("phaselab", "phasetool")]
FIELDS = ["date", "commit", "dirty", "machine", "lab", "model", "rate",
          "cpu_pct", "peak_pct", "iter_mean", "iter_max", "fallbacks"]
CPU_SLOWER = 0.10  # a time this much above the last recorded on this machine is flagged
ITER_RISE = 0.05   # --check fails on mean iterations this much above the baseline


def run(cmd, **kw):
    return subprocess.run(cmd, cwd=ROOT, check=True, text=True, **kw)


def build():
    if not (BUILD / "CMakeCache.txt").exists():
        gen = ["-G", "Ninja"] if shutil.which("ninja") else []
        run(["cmake", "-S", ".", "-B", str(BUILD), *gen,
             "-DPEDALLAB_BUILD_PLUGINS=OFF", "-DCMAKE_BUILD_TYPE=Release"], stdout=subprocess.DEVNULL)
    run(["cmake", "--build", str(BUILD), "--config", "Release", "--target", *[t for _, t in LABS]],
        stdout=subprocess.DEVNULL)


def tool(name):
    for p in (BUILD / "tools" / name, BUILD / "tools" / "Release" / f"{name}.exe"):
        if p.exists():
            return str(p)
    sys.exit(f"{name} was not built")


def machine():
    name = platform.processor() or platform.machine()
    if sys.platform.startswith("linux"):
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"):
                name = line.split(":", 1)[1].strip()
                break
    elif sys.platform == "darwin":
        name = subprocess.run(["sysctl", "-n", "machdep.cpu.brand_string"], text=True,
                              capture_output=True).stdout.strip() or name
    return f"{platform.system()} · {name}"


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, text=True, capture_output=True).stdout.strip()


def measure(runs):
    """Every model's line from the three tools, as dicts of FIELDS (date..machine filled in)."""
    pin = ["taskset", "-c", "2"] if shutil.which("taskset") else []
    stamp = {"date": datetime.datetime.now().isoformat(timespec="seconds"),
             "commit": git("rev-parse", "--short", "HEAD"),
             "dirty": "1" if git("status", "--porcelain", "--", ".", ":!bench") else "0",
             "machine": machine()}
    rows = []
    for lab, exe in LABS:
        print(f"{lab}...", file=sys.stderr, flush=True)
        out = run([*pin, tool(exe), "bench", str(runs)], capture_output=True).stdout
        rows += [{**stamp, **r} for r in csv.DictReader(out.splitlines(), delimiter="\t")]
    return rows


def model_names():
    """Display name of every model, keyed lab/model."""
    names = {}
    for lab, exe in LABS:
        for line in run([tool(exe), "models"], capture_output=True).stdout.splitlines():
            parts = line.split("\t")
            names[f"{lab}/{parts[0]}"] = parts[1]
    return names


def read(path):
    if not path.exists():
        return []
    with path.open(newline="") as f:
        return list(csv.DictReader(f))


def write(path, rows, append=False):
    new = not append or not path.exists()
    path.parent.mkdir(exist_ok=True)
    with path.open("a" if append else "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS, lineterminator="\n")
        if new:
            w.writeheader()
        w.writerows({k: r[k] for k in FIELDS} for r in rows)


def record(rows):
    write(BASELINE, rows)
    write(HISTORY, rows, append=True)


def key(r):
    return (r["lab"], r["model"], r["rate"])


def last_by_key(history, same_machine=None):
    last = {}
    for r in history:
        if same_machine is None or r["machine"] == same_machine:
            last[key(r)] = r
    return last


def change(now, before, field):
    if before is None or float(before[field]) == 0:
        return ""
    d = float(now[field]) / float(before[field]) - 1
    return f"{d:+.0%}" + (" ▲" if d > CPU_SLOWER else "")


def table(rows, history, names):
    before = last_by_key(history, rows[0]["machine"])
    by = {key(r): r for r in rows}
    print(f"\n{'model':<26}{'Normal':>9}{'':>7}{'High':>9}{'':>7}{'slowest':>9}{'iter/sample':>13}{'fallbacks':>11}")
    for r in rows:
        if r["rate"] != "96000":
            continue
        hi = by.get((r["lab"], r["model"], "192000"), r)
        k = key(r)
        name = names.get(f"{r['lab']}/{r['model']}", r["model"])
        print(f"{name:<26}{float(r['cpu_pct']):8.1f}%{change(r, before.get(k), 'cpu_pct'):>7}"
              f"{float(hi['cpu_pct']):8.1f}%{change(hi, before.get(key(hi)), 'cpu_pct'):>7}"
              f"{float(hi['peak_pct']):8.0f}%{float(r['iter_mean']):13.2f}{int(r['fallbacks']) + int(hi['fallbacks']):11d}")
    print("\n% of one core per channel (Normal: circuit at 96 kHz, High: 192 kHz); change against the last"
          " recorded run on this machine; slowest: at High, the slowest\n1.33 ms (a 64-sample buffer at 48 kHz) against its real-time budget, over 100 % a dropout.")


def check(rows, baseline):
    last = last_by_key(baseline)
    failed = False
    for r in rows:
        b = last.get(key(r))
        name = f"{r['lab']}/{r['model']} at {int(r['rate']) // 1000} kHz"
        if b is None:
            print(f"  new   {name}: {float(r['iter_mean']):.3f} iterations/sample (not in the baseline)")
            continue
        rise = float(r["iter_mean"]) / float(b["iter_mean"]) - 1
        more = int(r["fallbacks"]) - int(b["fallbacks"])
        bad = rise > ITER_RISE or more > 0
        failed |= bad
        if bad or abs(rise) > 0.005 or int(r["fallbacks"]) != int(b["fallbacks"]):
            print(f"  {'FAIL' if bad else 'ok  '}  {name}: {float(r['iter_mean']):.3f} iterations/sample"
                  f" ({rise:+.1%} on {b['commit']}), fallbacks {r['fallbacks']} (was {b['fallbacks']})")
    if failed:
        print(f"\nThe solver works harder than in the baseline (more than {ITER_RISE:.0%} more"
              " iterations, or more fallbacks). If that is intended, record a run: tools/bench.py --record")
    else:
        print("Newton iterations and fallbacks: no rise against the baseline.")
    return 1 if failed else 0


def report(history, current, names):
    data = {"history": history, "current": current, "baseline": read(BASELINE), "names": names,
            "cpuSlower": CPU_SLOWER, "iterRise": ITER_RISE}
    page = TEMPLATE.read_text().replace("/*DATA*/null", json.dumps(data).replace("</", "<\\/"))
    REPORT.parent.mkdir(exist_ok=True)
    REPORT.write_text(page)
    print(f"report: {REPORT}")
    summary(read(BASELINE), names)


LAB_NAMES = {"wahlab": "WahLab", "fuzzlab": "FuzzLab", "phaselab": "PhaseLab"}
# The chart in the plugins' look (core/plugin/Theme.h): dark panels, cream text, amber.
LOOK = {"panel": "#222224", "inset": "#1b1b1d", "text": "#e9e4d8", "dim": "#8f8f94", "grid": "#333336",
        "axis": "#4a4a4e", "normal": "#4a8bd8", "high": "#eaa03c"}
FONT = "system-ui, -apple-system, Segoe UI, Helvetica, Arial, sans-serif"


def models_of(rows, names):
    """(lab, model name, Normal %, High %) per model."""
    out, by = [], {key(r): float(r["cpu_pct"]) for r in rows}
    for r in rows:
        if r["rate"] == "96000":
            out.append((r["lab"], names.get(f"{r['lab']}/{r['model']}", r["model"]), by[key(r)],
                        by.get((r["lab"], r["model"], "192000"), 0.0)))
    return out


def esc(text):
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def chart(models):
    """% of one core per model, Normal over High, 0..100 %: a panel per pedal, as in the plugins."""
    c = LOOK
    W, pad, x0, x1 = 780, 16, 190, 700
    sx = lambda v: x0 + (x1 - x0) * min(v, 100.0) / 100.0
    labs = []
    for m in models:
        if not labs or labs[-1][0] != m[0]:
            labs.append((m[0], []))
        labs[-1][1].append(m)
    caps = f'font-weight="600" letter-spacing="1.6" font-size="11.5"'
    body, y = [], 70
    for lab, rows in labs:
        h = 34 + 30 * len(rows) + 26
        body.append(f'<rect x="{pad}" y="{y}" width="{W - 2 * pad}" height="{h}" rx="10" fill="{c["inset"]}" '
                    f'stroke="{c["text"]}" stroke-opacity="0.14"/>')
        body.append(f'<text x="{W / 2}" y="{y + 22}" text-anchor="middle" {caps} fill="{c["text"]}">'
                    f'{esc(LAB_NAMES.get(lab, lab).upper())}</text>')
        top, bottom = y + 34, y + 34 + 30 * len(rows)
        for v in (0, 25, 50, 75, 100):
            body.append(f'<line x1="{sx(v)}" x2="{sx(v)}" y1="{top}" y2="{bottom}" '
                        f'stroke="{c["axis"] if v == 0 else c["grid"]}"/>')
            body.append(f'<text x="{sx(v)}" y="{bottom + 16}" text-anchor="middle" font-size="10.5" '
                        f'fill="{c["dim"]}">{v} %</text>')
        for i, (_, name, normal, high) in enumerate(rows):
            ry = top + 30 * i
            body.append(f'<text x="{x0 - 14}" y="{ry + 19}" text-anchor="end" fill="{c["text"]}">{esc(name)}</text>')
            for by, v, col in ((ry + 6, normal, c["normal"]), (ry + 17, high, c["high"])):
                w, r = max(sx(v) - x0, 2.0), 3
                if w > r:
                    body.append(f'<path d="M{x0} {by}h{w - r:.1f}a{r} {r} 0 0 1 {r} {r}v{8 - 2 * r}a{r} {r} 0 0 1 -{r} {r}'
                                f'h-{w - r:.1f}z" fill="{col}"/>')
                else:
                    body.append(f'<rect x="{x0}" y="{by}" width="{w:.1f}" height="8" fill="{col}"/>')
                body.append(f'<text x="{x0 + w + 6:.1f}" y="{by + 8}" font-size="11" fill="{c["dim"]}">{v:.1f} %</text>')
        y += h + 12
    H = y + 4
    head = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
            f'font-family="{FONT}" font-size="13">',
            f'<rect x="0.5" y="0.5" width="{W - 1}" height="{H - 1}" rx="14" fill="{c["panel"]}" '
            f'stroke="{c["text"]}" stroke-opacity="0.14"/>',
            f'<text x="{W / 2}" y="30" text-anchor="middle" {caps} fill="{c["text"]}">CPU · % OF ONE CORE PER CHANNEL</text>']
    for i, (label, col) in enumerate([("Normal (circuit at 96 kHz)", c["normal"]), ("High (192 kHz)", c["high"])]):
        lx = W / 2 - 170 + i * 200
        head.append(f'<rect x="{lx}" y="43" width="14" height="10" rx="2" fill="{col}"/>')
        head.append(f'<text x="{lx + 20}" y="52" font-size="12" fill="{c["dim"]}">{label}</text>')
    return "\n".join(head + body + ["</svg>"]) + "\n"


def summary(rows, names):
    """bench/README.md and its chart, from the baseline."""
    if not rows:
        return
    models = models_of(rows, names)
    (SUMMARY.parent / "cpu.svg").write_text(chart(models))
    r = rows[0]
    system, _, cpu = r["machine"].partition(" · ")
    SUMMARY.write_text(f"""<!-- Written by tools/bench.py from bench/baseline.csv: change the script, not this file. -->
# CPU use

How much of one CPU core each model takes while you play. Lower is lighter.

<img src="cpu.svg" alt="Bar chart: the % of one CPU core every model takes, at Normal and High quality" width="780">

- **Per channel.** A mono guitar on a stereo track runs one channel; a stereo source runs two,
  twice the figure.
- **Quality**, in the gear ⚙: *Normal* runs the circuit at 88-96 kHz, *High* at 176-192 kHz for
  about twice the CPU. WahLab and FuzzLab start at High, PhaseLab at Normal. Running many copies?
  Pick Normal.
- **Measured** on an {cpu or system} ({system}), {r["date"][:10]}, at commit {r["commit"]}{" with changes" if r["dirty"] == "1" else ""}:
  every model plays the same plucked riff, softly then hard, with its knobs moving. A slower
  computer needs more.
""")
    print(f"summary: {SUMMARY}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--record", action="store_true", help="make the run the baseline and add it to the history")
    ap.add_argument("--check", action="store_true", help="iterations and fallbacks against the baseline")
    ap.add_argument("--open", action="store_true", help="open the report")
    ap.add_argument("--report", action="store_true", help="no run: the report from the history only")
    ap.add_argument("--runs", type=int, default=5, help="runs per model, the best time kept (default 5)")
    a = ap.parse_args()

    build()
    history = read(HISTORY)
    names = model_names()
    if a.report:
        rows = []
    else:
        rows = measure(1 if a.check else a.runs)
        if a.check:
            return check(rows, read(BASELINE))
        table(rows, history, names)
        if a.record:
            record(rows)
            history = read(HISTORY)
    report(history, [] if a.record else rows, names)
    if a.open:
        webbrowser.open(REPORT.as_uri())
    return 0


if __name__ == "__main__":
    sys.exit(main())
