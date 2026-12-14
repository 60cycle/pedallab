# WahLab demo video plan

A plan for a video that shows all six models: what to play on each, and which guitar,
pedals and amp go around it. Songs are **style references**. Gear credited to a player
is from memory and should be checked before it goes into any published copy.

## Structure

1. **Intro (10 s).** The pedal on screen, the display showing the resonant peak while it sweeps.
2. **Comparison (≈60 s).** One riff, every model, same chain, same pedal motion (see "Recording").
   The models are level-matched (`levelTrimDb`), so what changes is the voice and the sweep.
3. **Showcases (15–20 s each).** Each model in the style it suits best (below).
4. **Controls (≈45 s).** Q and RANGE on Color 70 and Boomer, RESPONSE curves, BOOST footswitch,
   AUTO (Envelope on a funk part, LFO on a slow chord).
5. **Outro.** Model menu, all six names on screen.

## Recording

- **Record the guitar dry (DI) once and reamp it.** Every model then gets the same
  performance, which keeps the comparison honest.
- **Automate the `pedal` parameter.** Record one pedal pass (expression pedal or MIDI CC), then
  copy the automation lane to every model's track. Same motion everywhere.
- **SOURCE follows what comes before the wah:**
  - The wah first, straight after the guitar: *Vintage + single coil* or *Vintage + humbucker*, to match the guitar.
  - Anything before it (compressor, fuzz, buffer): *Buffered / line*.
- **QUALITY:** use *High* for the final render.
- Keep the amp's gain the same across the comparison section. Change it only in the showcases.

## Comparison riff

Something that shows a plucked note, a chord and a held note in about 8 bars. For example:
a muted 16th-note figure on the low strings, a 7#9 stab, then a bent note held for one bar
while the pedal goes heel → toe → heel.

Chain: single-coil guitar (neck or middle) → **WahLab** (SOURCE single coil, RESPONSE
Original, Q and RANGE centre) → clean-edge amp (Plexi- or AC30-style, just breaking up) →
2×12 or 4×12 cab sim → light room reverb.

## Showcases

### Classic 95 (`gcb95`): rock and metal lead

The reference. Medium Q and a bright, cutting toe that sits on top of a high-gain mix.

| | |
|---|---|
| Style | Hard rock / metal solo, the pedal rocked in time with the beat (8ths or quarter notes) |
| References | Metallica "Enter Sandman" solo; Guns N' Roses "Sweet Child o' Mine" solo |
| Guitar | Humbuckers, bridge pickup (Les Paul or superstrat) |
| Before the wah | Nothing (SOURCE: *Vintage + humbucker*) |
| WahLab | RESPONSE Original, Q centre, RANGE centre; BOOST on for the solo |
| After the wah | Tube Screamer-style overdrive as a tight boost (drive low, level high) |
| Amp | Hot-rodded Marshall (JCM800-style) for Slash, or Mesa Mark-style, mids scooped, for Hammett |
| Cab | 4×12 V30 or Greenback, SM57 on the cone edge |
| Time effects | Short slapback delay (≈350 ms, low mix) and a little hall reverb |

### Brit 67 (`v847`): 60s blues-rock

Nearly the same filter as the Classic 95 but softer and smoother: vintage rather than aggressive.

| | |
|---|---|
| Style | Late-60s blues-rock: single-note riffs, chord stabs, slow vocal sweeps |
| References | Hendrix "Voodoo Child (Slight Return)" intro; Cream "White Room" |
| Guitar | Strat neck or middle pickup (Hendrix), or SG/335 neck humbucker with the tone rolled back a little (Clapton) |
| Before the wah | Nothing (SOURCE matches the guitar) |
| WahLab | RESPONSE Original, Q centre; RANGE a touch down (−2 st) for a darker heel |
| After the wah | Fuzz Face-style fuzz (germanium, fuzz high, guitar volume around 7 to clean it up) → Uni-Vibe-style chorus for Hendrix; nothing for Clapton |
| Amp | Marshall Plexi (Super Lead), loud and edge-of-breakup |
| Cab | 4×12 Greenback |
| Time effects | Room reverb only; no delay |

Funk alternative (also works on Classic 95): Strat/Tele middle position → compressor →
WahLab (SOURCE *Buffered / line*, RESPONSE Fast toe) → clean Fender Twin-style amp or a Roland JC-120.
16th-note "wacka-wacka" muted chords in the style of Isaac Hayes's "Theme from Shaft". Also
use this part for the AUTO → Envelope demo.

### Color 70 (`colorsound`): British fuzz-wah

Deepest heel of all (323 Hz), high Q, lots of gain: thick and vocal.

| | |
|---|---|
| Style | Early-70s British fuzz lead: slow singing lines, the pedal parked part-way ("cocked wah") for a nasal lead tone |
| References | Jeff Beck-style 70s lead (the Colorsound is the wah most associated with Beck) |
| Guitar | Strat or Les Paul, bridge pickup |
| Before the wah | **Fuzz before the wah:** Tone Bender-style (MkII), so the high Q has rich harmonics to work on (SOURCE: *Buffered / line*) |
| WahLab | RESPONSE Original; Q +0.3 to +0.5 to exaggerate the vowel; RANGE centre |
| After the wah | Nothing |
| Amp | Hiwatt DR103 or Marshall Plexi, clean headroom (the fuzz does the dirt) |
| Cab | 4×12 Fane or Greenback |
| Time effects | Tape-echo-style delay (≈450 ms, 2–3 repeats), plate reverb |

Show in this clip: one phrase played heel → toe, then the same phrase with the pedal parked
around 40 %.

### Boomer (`boomerang`): talking wah and doom

Narrow sweep (408 Hz – 1.34 kHz), a very resonant heel (Q 18, +35 dB): it talks more than it quacks.

| | |
|---|---|
| Style A | Slow "talking" phrases: bend a note and follow it with the pedal ("yow", "wow") |
| Style B | Stoner/doom riff with the wah parked near the heel into a big fuzz: a growl, not a sweep |
| Guitar | SG or Les Paul, neck humbucker |
| Before the wah | A: compressor (SOURCE *Buffered / line*). B: nothing (SOURCE *Vintage + humbucker*) |
| WahLab | RESPONSE Even sweep; Q centre; RANGE centre. Stay out of the high-Q / low-range corner: it oscillates at Q +1 below −4 semitones, and at stock Q below −12 (`wahtool stability`) |
| After the wah | A: nothing. B: Big Muff-style fuzz, sustain high, tone around noon |
| Amp | A: Fender Bassman/Deluxe-style clean. B: Orange- or Sunn-style, loud and dark |
| Cab | A: 1×12 or 2×12 open back. B: 4×12 or 8×10-style, plus a bit of room mic |
| Time effects | A: spring reverb. B: none, or a long dark reverb on the last chord |

### Bad Pony 2 (`badhorsie2`): smooth high-gain lead

Low Q (2.5–4.5): a wide, smooth, unquacky sweep that does not get harsh with gain.

| | |
|---|---|
| Style | Modern shred / legato lead: long sweeps across a whole phrase, whammy dives |
| References | Steve Vai "Bad Horsie" (*Alien Love Secrets*, 1995), the song the pedal is named after |
| Guitar | Superstrat with a locking trem (JEM-style), bridge humbucker |
| Before the wah | Nothing (SOURCE: *Vintage + humbucker*) |
| WahLab | RESPONSE Original; Q centre; RANGE centre; BOOST on |
| After the wah | Light overdrive as a boost |
| Amp | Modern high-gain head (Carvin Legacy / 5150 / Bogner-style), mids up |
| Cab | 4×12 V30 |
| Time effects | Stereo delay (≈420 ms dotted 8th, low mix) and a big plate reverb |

### Bad Pony 2 Contour (`badhorsie2contour`): the moving second peak

The same pedal through its second resonant filter (470 Hz – 3.3 kHz, the CONTOUR knob).

| | |
|---|---|
| Style | The same lead chain and the same phrase as Bad Pony 2, played three times: CONTOUR low, centre, high |
| References | Also "Bad Horsie" (Morley pitches Contour mode as getting closer to that track's tone) |
| Chain | Identical to Bad Pony 2, so the only change is the mode and the knob |
| Show | Hold the pedal still and turn CONTOUR slowly: the second formant moving on its own is the hook of this model |

## Controls section shot list

- **Q:** Color 70, held note, Q from −1 to +1 with the pedal parked at mid.
- **RANGE:** Boomer, the same riff at RANGE −4 st, centre, +6 st (stay clear of oscillation).
- **RESPONSE:** Classic 95, one slow heel→toe pass each on Original, Even sweep, Fast heel, Fast toe,
  with the display's peak readout in frame.
- **BOOST:** stomp it mid-solo on Bad Pony 2.
- **AUTO:** Envelope on the funk part (SENS so that picking hard opens it), then LFO on a slow
  clean chord (RATE slow, DEPTH about 70 %).
