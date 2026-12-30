# Release scale

`tools/release.py` sends this file to Claude, with the commits and the diff since the last
release. Claude uses it to pick the version bump and to write the release notes. Edit it to
change how releases are judged.

PedalLab is a set of guitar pedal plugins (VST3, Audio Unit, LV2): WahLab, FuzzLab,
PhaseLab, CompLab, SpringLab and EchoLab, each a simulation of real circuits. People use them in a DAW and save
projects with them.

## Picking the bump

Judge the change as a guitarist using the plugins sees it, not by how big the code change is.

- **patch**: nothing new to learn, and saved projects sound the same. Bug fixes, CPU savings
  that keep the sound, visual polish, docs, build or tooling changes. A patch can be large in
  code and still be a patch.
- **minor**: something new to try or notice. A new model, lab, knob, setting or preset; a
  model voiced closer to the real pedal; a clearly changed behaviour of an existing feature.
- **major**: what someone saved no longer works as it did. A saved project or preset no longer
  loads, loses a setting or sounds different (a model's sound changed, a parameter or model
  removed or renamed), or a host no longer finds the plugin.

Rules:

- While the version is **0.x**, a breaking change is a **minor** bump. Never propose major on
  0.x; 1.0.0 is a deliberate choice made with `--bump major`.
- Pick the highest level that any single change deserves.
- When unsure between two levels, pick the lower one.
- If the changes only touch the release tooling, the benchmark, docs or tests, choose patch.

## Writing the notes

- Write for guitarists, not for developers. Say what changed for them: "The Big Muff uses less
  CPU", not "chord method in DKCircuit".
- Use a Markdown bullet list. With more than about five items, group them under `### New`,
  `### Improved` and `### Fixed`, and leave out any group that has nothing in it. Name the lab
  a bullet is about (WahLab, FuzzLab, PhaseLab, CompLab, SpringLab, EchoLab) when it is about one.
- Use the models' menu names (Classic 95, Si Face, Uni-Vibe), not their ids.
- Leave out purely internal work such as refactors, renames and code moves, unless it changes
  what the user hears or sees. If nothing user-visible changed, write one bullet like
  "Internal improvements".
- Don't add a title, the version number, commit hashes or file paths. The release page shows
  the version already.
- Keep each bullet to one line.

## The reason

Write one sentence that names the change that decided the level.
