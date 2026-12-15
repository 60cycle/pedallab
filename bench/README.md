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

<details>
<summary>The figures as a table</summary>

| Pedal | Model | Normal | High |
|---|---|---:|---:|
| WahLab | Classic 95 | 3.6 % | 7.1 % |
| WahLab | Brit 67 | 3.6 % | 7.1 % |
| WahLab | Color 70 | 3.8 % | 7.3 % |
| WahLab | Boomer | 3.6 % | 7.1 % |
| WahLab | Wild Horso | 7.7 % | 15.0 % |
| WahLab | Wild Horso Contour | 7.8 % | 15.1 % |
| FuzzLab | Si Face | 5.1 % | 10.5 % |
| FuzzLab | Ge Face | 5.0 % | 9.9 % |
| FuzzLab | Range 66 | 2.3 % | 4.5 % |
| FuzzLab | Bender II | 8.6 % | 16.3 % |
| FuzzLab | Muff 77 | 17.8 % | 29.7 % |
| FuzzLab | Octavia | 14.3 % | 27.9 % |
| PhaseLab | Phase 90 | 20.1 % | 37.3 % |
| PhaseLab | Phase 45 | 5.6 % | 10.9 % |
| PhaseLab | Uni-Vibe | 41.5 % | 80.9 % |
| PhaseLab | Small Stone | 39.7 % | 76.3 % |
| PhaseLab | Tremulator | 3.1 % | 6.0 % |

</details>
