---
name: release
description: Release PedalLab — version, notes, tag and a draft release via tools/release.py; GitHub Actions builds every lab on all three platforms and publishes it.
argument-hint: "[major|minor|patch] [dry-run]"
disable-model-invocation: true
allowed-tools: Bash(python3 tools/release.py:*)
---

Run the release script from the repo root. It does the local part (checks, version, notes, commit, tag, push, draft release); the `Release` workflow (`.github/workflows/release.yml`) then builds WahLab, FuzzLab, PhaseLab, CompLab, SpringLab and EchoLab on Windows, macOS and Linux with `build.yml` (every test included), adds the three zips and the Windows and macOS installers to the release and publishes it. Don't do any of those steps by hand.

Arguments: `$ARGUMENTS`

1. Build the command: `python3 tools/release.py --yes`, plus `--bump <level>` if the arguments name major, minor or patch, plus `--dry-run` if they say dry run. Run exactly that, alone, with the Bash tool and `run_in_background: true`, then wait for it to finish.
2. Report the result in a few lines: the version, the notes it printed, and the two links it ends with (the workflow run, which takes some twenty minutes, and the release page, a draft until the workflow publishes it). If it failed, quote the `✗` line and the remaining steps it printed; don't retry or work around it, tell the user.
3. If asked how the build went, check the run with `gh run list -R 60cycle/pedallab --workflow release.yml --limit 1` and `gh run view <id> -R 60cycle/pedallab`; a failed run can be repeated from the Actions tab (Run workflow, with the tag).
