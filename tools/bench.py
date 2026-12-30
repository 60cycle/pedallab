#!/usr/bin/env python3
"""CPU benchmark of every model of every lab, with a history of the solver's work and a report.

    tools/bench.py              run (best of 5), print the table, write bench/report.html
    tools/bench.py --record     ... and add the run's counts to bench/history.csv (commit it)
                                and write bench/README.md and bench/cpu.svg from its times
    tools/bench.py --check      Newton iterations and fallbacks against the history: exit 1
                                on a rise (one run)
    tools/bench.py --open       ... and open the report in the browser
    tools/bench.py --report     no run and no build: write the report from the history only (with
                                --open to show it)

It builds every lab's tool (wahtool, fuzztool, phasetool, comptool, springtool, echotool) in Release into
build/bench (no JUCE), runs their `bench` command (core/tools/Bench.h), pinned to one core where
taskset exists.

The history keeps only the counts, the same on any machine for the same build: instructions per
sample (mean, and in the busiest block: what makes the slowest block slow), Newton iterations
per sample (mean, max, busiest block), the full ones among them (mean, busiest block: those that
factor the step's matrix, where the rest reuse the last one's) and fallbacks. The instructions come from the CPU's counter
through Linux perf events, which a run needs: kernel.perf_event_paranoid at 2 or less (see
COUNTER_HELP). --check needs only the iterations and fallbacks, so CI runs it without.
The times mean something only on the machine that measured them, so the report shows the
current run's and nothing keeps them, but for GitHub's readers bench/README.md and its chart
(bench/cpu.svg): the CPU use of every model at the latest recorded run, on the machine named
there. Standard library only.
"""

import argparse
import csv
import datetime
import json
import os
import platform
import shutil
import subprocess
import sys
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build" / "bench"
HISTORY = ROOT / "bench" / "history.csv"
REPORT = ROOT / "bench" / "report.html"
TEMPLATE = Path(__file__).resolve().parent / "bench-report.html"
SUMMARY = ROOT / "bench" / "README.md"
LABS = [("wahlab", "wahtool"), ("fuzzlab", "fuzztool"), ("phaselab", "phasetool"),
        ("complab", "comptool"),
        ("springlab", "springtool"), ("echolab", "echotool")]
RATES = ["96000", "192000"]  # the circuit's rate at Normal and at High quality (Bench.h's kRates)
FIELDS = ["date", "commit", "dirty", "compiler", "lab", "model", "rate", "instr", "instr_peak",
          "iter_mean", "iter_max", "iter_peak", "full_mean", "full_peak", "fallbacks"]
ITER_RISE = 0.05   # --check fails on mean or busiest-block iterations, all or full, this much above the last recorded
INSTR_RISE = 0.02  # instructions this much above the last recorded are flagged in the table
NOISE = 0.005      # a count that moves less than this has not changed: --check does not print it, the report's
                   # history leaves out a run with no count moved past it (nor a fallback more or less)
PARANOID = Path("/proc/sys/kernel/perf_event_paranoid")
COUNTER_HELP = """The benchmark counts instructions with the CPU's counter (Linux perf events), and this
system does not let it. Allow it for this boot, and to keep it, from every boot:

    sudo sysctl kernel.perf_event_paranoid=2
    echo kernel.perf_event_paranoid=2 | sudo tee /etc/sysctl.d/60-perf.conf"""


def run(cmd, **kw):
    return subprocess.run(cmd, cwd=ROOT, check=True, text=True, **kw)


def build():
    if not (BUILD / "CMakeCache.txt").exists():
        gen = ["-G", "Ninja"] if shutil.which("ninja") else []
        run(["cmake", "-S", ".", "-B", str(BUILD), *gen,
             "-DPEDALLAB_BUILD_PLUGINS=OFF", "-DCMAKE_BUILD_TYPE=Release"], stdout=subprocess.DEVNULL)
    run(["cmake", "--build", str(BUILD), "--config", "Release", "--target", *[t for _, t in LABS]],
        stdout=subprocess.DEVNULL)


def built(name):
    for p in (BUILD / "tools" / name, BUILD / "tools" / "Release" / f"{name}.exe"):
        if p.exists():
            return str(p)
    return None


def tool(name):
    return built(name) or sys.exit(f"{name} was not built")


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


def counter_allowed():
    """Whether this system lets a program count its own instructions (Linux perf events)."""
    try:
        return int(PARANOID.read_text()) <= 2
    except (OSError, ValueError):
        return False


def compiler():
    """The compiler of the bench build, as CMake found it: the instructions depend on it."""
    for f in BUILD.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"):
        text = f.read_text()
        get = lambda k: text.split(f'set({k} "', 1)[1].split('"', 1)[0] if f'set({k} "' in text else ""
        return f"{get('CMAKE_CXX_COMPILER_ID')} {get('CMAKE_CXX_COMPILER_VERSION')}".strip()
    return ""


def measure(runs):
    """Every model's line from the three tools, with the date, commit, machine and compiler of the run."""
    pin = []
    if shutil.which("taskset"):  # core 2, off the system's busiest, where the machine has it
        cores = os.sched_getaffinity(0)
        pin = ["taskset", "-c", str(2 if 2 in cores else max(cores))]
    stamp = {"date": datetime.datetime.now().isoformat(timespec="seconds"),
             "commit": git("rev-parse", "--short", "HEAD"),
             "dirty": "1" if git("status", "--porcelain", "--", ".", ":!bench") else "0",
             "machine": machine(), "compiler": compiler()}
    rows = []
    for lab, exe in LABS:
        print(f"{lab}...", file=sys.stderr, flush=True)
        out = run([*pin, tool(exe), "bench", str(runs)], capture_output=True).stdout
        rows += [{**stamp, **r} for r in csv.DictReader(out.splitlines(), delimiter="\t")]
    return rows


def model_names():
    """Display name of every model, keyed lab/model; none for a lab whose tool is not built (the
    report then shows the model's id)."""
    names = {}
    for lab, exe in LABS:
        if not built(exe):
            continue
        for line in run([built(exe), "models"], capture_output=True).stdout.splitlines():
            parts = line.split("\t")
            names[f"{lab}/{parts[0]}"] = parts[1]
    return names


def read_history():
    if not HISTORY.exists():
        return []
    with HISTORY.open(newline="") as f:
        return list(csv.DictReader(f))


def record(rows):
    """The run's counts onto the history; its times only into bench/README.md (summary)."""
    new = not HISTORY.exists()
    HISTORY.parent.mkdir(exist_ok=True)
    with HISTORY.open("a", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS, lineterminator="\n")
        if new:
            w.writeheader()
        w.writerows({k: r[k] for k in FIELDS} for r in rows)


def key(r):
    return (r["lab"], r["model"], r["rate"])


def last_by_key(history):
    return {key(r): r for r in history}


def change(now, before, field, rise):
    if before is None or not before.get(field) or float(before[field]) == 0:
        return ""
    d = float(now[field]) / float(before[field]) - 1
    return f"{d:+.1%}" + (" ▲" if d > rise else "")


def table(rows, history, names):
    before = last_by_key(history)
    by = {key(r): r for r in rows}
    print(f"\n{'model':<26}{'Normal':>9}{'High':>9}{'slowest':>9}{'instr/sample':>14}{'':>9}"
          f"{'busiest':>9}{'iter/sample':>13}{'full':>7}{'fallbacks':>11}")
    for r in rows:
        if r["rate"] != RATES[0]:
            continue
        hi = by.get((r["lab"], r["model"], RATES[1]), r)
        name = names.get(f"{r['lab']}/{r['model']}", r["model"])
        print(f"{name:<26}{float(r['cpu_pct']):8.1f}%{float(hi['cpu_pct']):8.1f}%{float(hi['peak_pct']):8.0f}%"
              f"{float(r['instr']):14,.0f}{change(r, before.get(key(r)), 'instr', INSTR_RISE):>9}"
              f"{float(r['instr_peak']):9,.0f}{float(r['iter_mean']):13.2f}{float(r['full_mean']):7.2f}"
              f"{int(r['fallbacks']) + int(hi['fallbacks']):11d}")
    print("\n% of one core per channel (Normal: circuit at 96 kHz, High: 192 kHz); slowest: at High, the slowest"
          " 1.33 ms (a 64-sample buffer at 48 kHz)\nagainst its real-time budget, over 100 % a dropout. Instructions"
          " per sample at Normal, the change against the last recorded run, and in the busiest block.")


def check(rows, history):
    last = last_by_key(history)
    failed = False
    for r in rows:
        b = last.get(key(r))
        name = f"{r['lab']}/{r['model']} at {int(r['rate']) // 1000} kHz"
        if b is None:
            print(f"  new   {name}: {float(r['iter_mean']):.3f} iterations/sample (no recorded run)")
            continue
        rel = lambda f: float(r[f]) / float(b[f]) - 1
        rises = [rel(f) for f in ("iter_mean", "iter_peak", "full_mean", "full_peak")]
        more = int(r["fallbacks"]) - int(b["fallbacks"])
        bad = max(rises) > ITER_RISE or more > 0
        failed |= bad
        if bad or max(abs(d) for d in rises) > NOISE or more:
            print(f"  {'FAIL' if bad else 'ok  '}  {name}: {float(r['iter_mean']):.3f} iterations/sample"
                  f" ({rises[0]:+.1%} on {b['commit']}), busiest block {float(r['iter_peak']):.2f} ({rises[1]:+.1%});"
                  f" full {float(r['full_mean']):.3f} ({rises[2]:+.1%}), busiest block {float(r['full_peak']):.2f}"
                  f" ({rises[3]:+.1%}); fallbacks {r['fallbacks']} (was {b['fallbacks']})")
    if failed:
        print(f"\nThe solver works harder than in the recorded history (more than {ITER_RISE:.0%} more"
              " iterations or full iterations, on average or in the busiest block, or more fallbacks). If that is intended, record a run: tools/bench.py --record")
    else:
        print("Newton iterations and fallbacks: no rise against the recorded history.")
    return 1 if failed else 0


def report(history, current, recorded, names):
    data = {"history": history, "current": current, "recorded": recorded, "names": names,
            "iterRise": ITER_RISE, "instrRise": INSTR_RISE, "noise": NOISE,
            "labs": LAB_NAMES, "rates": RATES, "look": LOOK}
    page = TEMPLATE.read_text().replace("/*DATA*/null", json.dumps(data).replace("</", "<\\/"))
    REPORT.parent.mkdir(exist_ok=True)
    REPORT.write_text(page)
    print(f"report: {REPORT}")


LAB_NAMES = {"wahlab": "WahLab", "fuzzlab": "FuzzLab", "phaselab": "PhaseLab", "complab": "CompLab", "springlab": "SpringLab",
             "echolab": "EchoLab"}
# The chart and the report page in the plugins' look (core/plugin/Theme.h): dark panels, cream text, amber.
LOOK = {"panel": "#222224", "inset": "#1b1b1d", "text": "#e9e4d8", "dim": "#8f8f94", "grid": "#333336",
        "axis": "#4a4a4e", "normal": "#4a8bd8", "high": "#eaa03c"}
FONT = "system-ui, -apple-system, Segoe UI, Helvetica, Arial, sans-serif"


def models_of(rows, names):
    """(lab, model name, Normal %, High %) per model."""
    out, by = [], {key(r): float(r["cpu_pct"]) for r in rows}
    for r in rows:
        if r["rate"] == RATES[0]:
            out.append((r["lab"], names.get(f"{r['lab']}/{r['model']}", r["model"]), by[key(r)],
                        by.get((r["lab"], r["model"], RATES[1]), 0.0)))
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
    """bench/README.md and its chart, from a recorded run's times."""
    models = models_of(rows, names)
    (SUMMARY.parent / "cpu.svg").write_text(chart(models))
    r = rows[0]
    system, _, cpu = r["machine"].partition(" · ")
    SUMMARY.write_text(f"""<!-- Written by tools/bench.py --record: change the script, not this file. -->
# CPU use

How much of one CPU core each model takes while you play. Lower is lighter.

<img src="cpu.svg" alt="Bar chart: the % of one CPU core every model takes, at Normal and High quality" width="780">

- **Per channel.** A mono guitar on a stereo track runs one channel; a stereo source runs two,
  twice the figure.
- **Quality**, in the gear ⚙: *Normal* runs the circuit at 88-96 kHz, *High* at 176-192 kHz for
  about twice the CPU. Every lab starts at Normal.
- **Measured** on an {cpu or system} ({system}), {r["date"][:10]}, at commit {r["commit"]}{" with changes" if r["dirty"] == "1" else ""}:
  every model plays the same plucked riff, softly then hard, with its knobs moving. A slower
  computer needs more.
""")
    print(f"summary: {SUMMARY}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--record", action="store_true", help="add the run's counts to bench/history.csv")
    ap.add_argument("--check", action="store_true", help="iterations and fallbacks against the history")
    ap.add_argument("--open", action="store_true", help="open the report")
    ap.add_argument("--report", action="store_true", help="no run: the report from the history only")
    ap.add_argument("--runs", type=int, default=5, help="runs per model, the best time kept (default 5)")
    a = ap.parse_args()
    if not (a.check or a.report) and not counter_allowed():
        sys.exit(COUNTER_HELP)

    if not a.report:
        build()
    history = read_history()
    names = model_names()
    if a.report:
        rows = []
    else:
        rows = measure(1 if a.check else a.runs)
        if a.check:
            return check(rows, history)
        if any(not r["instr"] for r in rows):
            sys.exit("The CPU's counter counted no instructions (a virtual machine without it?).\n" + COUNTER_HELP)
        table(rows, history, names)
        if a.record:
            record(rows)
            summary(rows, names)
            history = read_history()
    report(history, rows, a.record, names)
    if a.open:
        webbrowser.open(REPORT.as_uri())
    return 0


if __name__ == "__main__":
    sys.exit(main())
