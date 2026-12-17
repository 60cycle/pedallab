# Refactoring leftovers

Everything still open after the refactoring of 2026-12-16 (see
[Refactoring Report.md](Refactoring%20Report.md) for what was done, and
[Refactoring Findings.md](Refactoring%20Findings.md) for the details of each item).

What the release needs from here (the hand test in a host, PhaseLab in CI's download, the sound
changes) is in [TODO.md](TODO.md), under "Before the first release".

## Later

- [ ] **DKCircuit's port table** (the plan's 11b), with CompLab's first new device type: one
  table in `prepare()` instead of the `firstXPort` chains, so a new device touches fewer places.
- [ ] **Small runtime points**, when that code is touched anyway:
  - The Learn race: `PedalInput::startLearn` sets `learnReset`, then `learning`. One block can
    count stale changes. One state handshake closes it.
  - The sweep meter: PhaseLab feeds it every oversampled sample, with a `std::log` for the
    Uni-Vibe and the Small Stone. Once per host sample is enough.
  - Text layouts: tooltips are parsed and laid out twice. About, SupportAsk and Tooltips rebuild
    their TextLayouts in every `paint()`.

## Found, not fixed

- [ ] **FuzzLab's switch-plate grip** (a bevel with hardened normals) gets different normals on
  every Blender run, by up to 0.13. Two renders of the same code differ over it, by up to 7/255
  in the preview, so its art never compares exactly.
- [ ] **The greybox preview** gives the materials named `chrome.001` (WahLab's rocker) and
  `rubber.001` (FuzzLab's and PhaseLab's switch plates) the default grey. `greybox_tone` matches
  exact names. This affects the preview only.
- [ ] **The bench report's charts** cut off the left of their axis labels ("10,000" shows as
  "),000").

## Housekeeping

- [ ] **renderhash**, the scratch host that hashes every sample a built plugin plays, could become
  a core tool for future refactors. Its source is still in a session's scratch folder
  (`~/.cache/claude-tmp/claude-1000/s/070528158009/scratchpad/renderhash/renderhash.cpp`), which a
  reboot may clear: move it first, if it is wanted.
- [ ] **The branch `phaselab-art`** is merged into main and can go. **`feat/realistic-ui`** is not
  merged (18 commits, the last on 2026-12-13): keep it or delete it.
