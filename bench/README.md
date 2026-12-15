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
- **Measured** on an AMD Ryzen 7 7700X 8-Core Processor (Linux), 2026-12-15, at commit eb38d38:
  every model plays the same plucked riff, softly then hard, with its knobs moving. A slower
  computer needs more.

<details>
<summary>The figures as a table</summary>

| Pedal | Model | Normal | High |
|---|---|---:|---:|
| WahLab | Classic 95 | 3.6 % | 7.1 % |
| WahLab | Brit 67 | 3.6 % | 7.2 % |
| WahLab | Color 70 | 3.8 % | 7.4 % |
| WahLab | Boomer | 3.7 % | 7.2 % |
| WahLab | Wild Horso | 7.7 % | 15.1 % |
| WahLab | Wild Horso Contour | 7.8 % | 15.2 % |
| FuzzLab | Si Face | 5.2 % | 10.6 % |
| FuzzLab | Ge Face | 5.1 % | 9.9 % |
| FuzzLab | Range 66 | 2.4 % | 4.6 % |
| FuzzLab | Bender II | 8.7 % | 16.4 % |
| FuzzLab | Muff 77 | 17.9 % | 29.7 % |
| FuzzLab | Octavia | 14.3 % | 28.0 % |
| PhaseLab | Phase 90 | 20.1 % | 37.6 % |
| PhaseLab | Phase 45 | 5.6 % | 10.9 % |
| PhaseLab | Uni-Vibe | 41.6 % | 81.0 % |
| PhaseLab | Small Stone | 39.9 % | 76.5 % |
| PhaseLab | Tremulator | 3.1 % | 6.0 % |

</details>
