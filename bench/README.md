<!-- Written by tools/bench.py from bench/history.csv: change the script, not this file. -->
# CPU use

How much of one CPU core each model takes while you play. Lower is lighter.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="cpu-light.svg">
  <img src="cpu-dark.svg" alt="Bar chart: the % of one CPU core every model takes, at Normal and High quality" width="760">
</picture>

- **Per channel.** A mono guitar on a stereo track runs one channel; a stereo source runs two,
  twice the figure.
- **Quality**, in the gear ⚙: *Normal* runs the circuit at 88-96 kHz, *High* at 176-192 kHz for
  about twice the CPU. WahLab and FuzzLab start at High, PhaseLab at Normal. Running many copies?
  Pick Normal.
- **Measured** on an AMD Ryzen 7 7700X 8-Core Processor (Linux), 2026-12-15, at commit b45f2c9 with changes:
  every model plays the same plucked riff, softly then hard, with its knobs moving. A slower
  computer needs more.
