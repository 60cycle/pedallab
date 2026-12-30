#!/usr/bin/env python3
"""Release: Claude reads the changes since the last `v*` tag, picks the semver bump by
tools/release-scale.md and writes the release notes. The script sets the version in
CMakeLists.txt, commits, tags, pushes, makes a draft GitHub release with the notes and starts
.github/workflows/release.yml with the tag, which builds every lab on every platform (with
build.yml, its tests included), adds the three zips and the Windows and macOS installers to
the release and publishes it.

    tools/release.py [--dry-run] [--yes] [--bump major|minor|patch]

--dry-run stops after showing the proposal; --yes skips the question (needed without a terminal,
e.g. from Claude Code: the /release skill); --bump overrides Claude's level. The first release
(no tag yet) publishes the version CMakeLists.txt has. Standard library only.
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = "60cycle/pedallab"
BRANCH = "main"
ROOT = Path(__file__).resolve().parent.parent
VERSION_FILE = ROOT / "CMakeLists.txt"  # project(PedalLab VERSION x.y.z): About and the update check
VERSION_LINE = re.compile(r"^(project\(PedalLab VERSION )(\d+)\.(\d+)\.(\d+)", re.M)
DIFF_LIMIT = 150_000  # diff text for Claude is cut here; the log and the stat always go in full
BUMPS = ("major", "minor", "patch")
SCHEMA = {
    "type": "object",
    "properties": {"bump": {"type": "string", "enum": list(BUMPS)}, "reason": {"type": "string"},
                   "notes": {"type": "string"}},
    "required": ["bump", "reason", "notes"],
    "additionalProperties": False,
}


def fail(text):
    print(f"\n✗ {text}", file=sys.stderr)
    sys.exit(1)


def out(*cmd, stdin=None):
    """A program's trimmed stdout, run in the repo; raises with its stderr on failure."""
    r = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True, input=stdin)
    if r.returncode != 0:
        raise RuntimeError(f"{' '.join(cmd[:2])} failed: {r.stderr.strip() or r.stdout.strip()}")
    return r.stdout.strip()


def try_out(*cmd):
    """out(), or None when the program fails (a missing tag, a missing tool)."""
    try:
        return out(*cmd)
    except (RuntimeError, OSError):
        return None


def run(*cmd):
    """A command with its output on the terminal."""
    print(f"\n> {' '.join(cmd)}", flush=True)
    if subprocess.run(cmd, cwd=ROOT).returncode != 0:
        raise RuntimeError(f"{' '.join(cmd[:2])} failed")


def current_version():
    m = VERSION_LINE.search(VERSION_FILE.read_text())
    if not m:
        fail("No `project(PedalLab VERSION x.y.z` line in CMakeLists.txt.")
    return f"{m[2]}.{m[3]}.{m[4]}"


def bumped(version, bump):
    major, minor, patch = map(int, version.split("."))
    return {"major": f"{major + 1}.0.0", "minor": f"{major}.{minor + 1}.0", "patch": f"{major}.{minor}.{patch + 1}"}[bump]


def set_version(version):
    text = VERSION_FILE.read_text()
    VERSION_FILE.write_text(VERSION_LINE.sub(lambda m: m[1] + version, text, count=1))


def preflight(dry_run):
    branch = out("git", "rev-parse", "--abbrev-ref", "HEAD")
    if branch != BRANCH:
        fail(f"Releases are made from {BRANCH}; this is {branch}.")
    if not dry_run and out("git", "status", "--porcelain"):
        fail("The working tree has changes: commit or stash them first.")
    out("git", "fetch", "--quiet", "origin", BRANCH)
    behind = int(out("git", "rev-list", "--count", f"HEAD..origin/{BRANCH}"))
    if behind:
        fail(f"{BRANCH} is {behind} commit(s) behind origin/{BRANCH}: pull first.")
    if try_out("gh", "auth", "status") is None:
        fail("The GitHub CLI is not logged in: run `gh auth login`.")
    if try_out("claude", "--version") is None:
        fail("The `claude` CLI is not on PATH (it picks the bump and writes the notes).")
    # A release of a private repository reaches nobody: the download and the plugins' update
    # check (core/plugin/UpdateCheck.cpp) both need it public.
    visibility = out("gh", "repo", "view", REPO, "--json", "visibility", "-q", ".visibility")
    if visibility != "PUBLIC" and not dry_run:
        fail(f"{REPO} is {visibility.lower()}: nobody else could download the release, and the update check "
             "would not see it. Make it public first.")


def changes_prompt(version, last_tag, log):
    scale = (ROOT / "tools" / "release-scale.md").read_text()
    parts = [
        "Decide the version bump for the next release of PedalLab (guitar pedal plugins: WahLab, FuzzLab,",
        "PhaseLab, CompLab, SpringLab and EchoLab, circuit simulations of real wahs, fuzzes, phasers, compressors, spring reverbs and analog echoes) and write its release notes,",
        "following the scale below. Answer with the structured output only.",
        f"\n<scale>\n{scale}\n</scale>",
        f"\nCurrent version: {version}. " + (f"Last release: {last_tag}." if last_tag else "There is no earlier release."),
        f"\n<commits>\n{log}\n</commits>",
    ]
    if last_tag:
        stat = out("git", "diff", "--stat", last_tag, "HEAD")
        diff = out("git", "diff", last_tag, "HEAD", "--", ".", ":(exclude)bench", ":(exclude)plugins/*/plugin/art")
        if len(diff) > DIFF_LIMIT:
            diff = f"{diff[:DIFF_LIMIT]}\n[… diff cut at {DIFF_LIMIT} characters]"
        parts += [f"\n<diffstat>\n{stat}\n</diffstat>", f"\n<diff>\n{diff}\n</diff>"]
    else:
        parts += ["\nThis is the first release: the bump is ignored, and the notes should introduce the four labs"
                  " and what sets them apart.",
                  f"\n<readme>\n{(ROOT / 'README.md').read_text()}\n</readme>"]
    return "\n".join(parts)


def ask_claude(prompt):
    print("Asking Claude for the bump and the release notes…", flush=True)
    raw = out("claude", "-p", "--output-format", "json", "--json-schema", json.dumps(SCHEMA),
              "--tools", "", "--no-session-persistence", "--strict-mcp-config",
              "--system-prompt", "You decide semantic version bumps and write user-facing release notes for audio plugins.",
              stdin=prompt)
    res = json.loads(raw)
    if res.get("is_error"):
        fail(f"Claude failed: {res.get('result', raw)}")
    p = res.get("structured_output") or json.loads(res["result"])
    if p.get("bump") not in BUMPS or not isinstance(p.get("notes"), str):
        fail(f"Unexpected answer from Claude: {raw}")
    return p


def confirm(bump):
    """Enter keeps the level, a level name changes it, anything else cancels."""
    answer = input("\nRelease? [Y/n, or major/minor/patch to change the level] ").strip().lower()
    if answer in ("", "y", "yes"):
        return bump
    return answer if answer in BUMPS else None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--dry-run", action="store_true", help="show the proposal, change nothing")
    ap.add_argument("--yes", action="store_true", help="release without asking")
    ap.add_argument("--bump", choices=BUMPS, help="the level, instead of Claude's")
    opts = ap.parse_args()

    preflight(opts.dry_run)
    current = current_version()
    last_tag = try_out("git", "describe", "--tags", "--abbrev=0", "--match", "v*")
    log = out("git", "log", "--no-merges", "--format=- %s%n%b", f"{last_tag}..HEAD" if last_tag else "HEAD")
    if not log:
        fail(f"Nothing to release: no commits since {last_tag}.")

    proposal = ask_claude(changes_prompt(current, last_tag, log))
    bump = opts.bump or proposal["bump"]
    # The first release publishes the version CMakeLists.txt has, unless told otherwise.
    next_version = lambda b: bumped(current, b) if last_tag or opts.bump else current

    print(f"\n{current} → {next_version(bump)}" + (f" ({bump})" if last_tag else " (first release)"))
    if last_tag:
        print(f"Claude: {proposal['bump']}: {proposal['reason']}"
              + (f" (overridden by --bump {opts.bump})" if opts.bump else ""))
    print(f"\n{proposal['notes']}")
    if opts.dry_run:
        print("\nDry run: nothing changed.")
        return

    if not opts.yes:
        if not sys.stdin.isatty():
            fail("No terminal to confirm on: pass --yes to release without asking.")
        bump = confirm(bump)
        if bump is None:
            print("Cancelled.")
            return
    version = next_version(bump)
    tag = f"v{version}"
    if try_out("git", "rev-parse", "--quiet", "--verify", f"refs/tags/{tag}") is not None:
        fail(f"Tag {tag} already exists.")

    notes = Path(tempfile.mkdtemp(prefix="pedallab-release-")) / "notes.md"
    notes.write_text(proposal["notes"] + "\n")
    # A draft: the workflow adds the zips and publishes it, so the previous release stays the
    # latest until this one is whole.
    gh_release = ["gh", "release", "create", tag, "--repo", REPO, "--title", f"PedalLab {tag}",
                  "--notes-file", str(notes), "--draft", "--verify-tag"]
    # Started from main rather than by the tag, so that its cache carries over between releases.
    gh_workflow = ["gh", "workflow", "run", "release.yml", "--repo", REPO, "--ref", BRANCH, "-f", f"tag={tag}"]
    try:
        if version != current:
            set_version(version)
            run("git", "add", "--", str(VERSION_FILE.relative_to(ROOT)))
            run("git", "commit", "--quiet", "-m", f"chore: release {tag}")
        run("git", "tag", "-a", tag, "-m", f"PedalLab {tag}")
        run("git", "push", "origin", BRANCH)
        run("git", "push", "origin", tag)
        run(*gh_release)
        run(*gh_workflow)
    except RuntimeError as e:
        quote = lambda args: " ".join(f'"{a}"' if re.search(r"[\s\\]", a) else a for a in args)
        fail(f"{e}. Steps before it are done; finish with:\n"
             f"  git push origin {BRANCH} {tag}\n  {quote(gh_release)}\n  {quote(gh_workflow)}")
    print(f"\n✓ PedalLab {tag} tagged; the release workflow builds and publishes it:")
    print(f"  https://github.com/{REPO}/actions/workflows/release.yml")
    print(f"  https://github.com/{REPO}/releases/tag/{tag}")


if __name__ == "__main__":
    main()
