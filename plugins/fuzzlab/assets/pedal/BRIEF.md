# FuzzLab pedal art: brief

What the FuzzLab editor's artwork needs, for whoever builds it in Blender. The plugin runs
today with a plain editor (`plugin/PluginEditor.*`); this art replaces it. Wiring the art into
the editor is separate code work (WahLab's `Art.*` and `Controls.*` show how), done once the art
exists.

## Start from WahLab

WahLab's pedal is the template: `plugins/wahlab/assets/pedal/build_pedal.py`, its renders and
its `plugin/art/release/manifest.json`. FuzzLab has to look like the same family, so it uses the
same scene and changes only what the list below says.

1. **Share what every lab has in common.** The floor, the powder-coat base texture and the
   scratch texture (`tex_floor.jpg`, `tex_base.jpg`, `tex_scratch.jpg`) move to
   `core/assets/pedal/`. So do the parts of `build_pedal.py` that every pedal uses: the
   materials, knob, toggle, footswitch, cable, screw, labels, lighting, camera, rendering and
   the art/manifest pipeline. Each lab keeps a short script with its own layout. WahLab's art
   must render the same as before. Its CMake check (`plugins/wahlab/CMakeLists.txt`) hashes the
   files listed in the manifest's `inputs`, so update those paths and re-render WahLab's
   preview art to confirm that nothing changed.
2. **The enclosure colour is a parameter.** FuzzLab is oxblood red `#6b1e1a`, in WahLab's
   textured powder-coat finish (WahLab is black). These stay the same for the whole family:
   the dark inset panels, the cream lettering, chrome-topped black knobs, amber LEDs, the wood
   floor, the cables. The colour plan for every lab is in `TODO.md` (PedalLab, Colours).
3. **No treadle.** FuzzLab is a stompbox-style slab: the same enclosure language, with the
   space WahLab's treadle takes given to the panels, the display and the footswitch.

## Controls

The plugin's parameters, which the art has to show. Names are the labels to print.

- **INPUT panel**
  - SOURCE: a 3-way toggle, BUF / SC / HB (as WahLab).
  - DRIVE: a knob, -12 to +24 dB.
  - GUITAR: a knob, 0 to 10. The guitar's own volume knob, the control that cleans a fuzz up.
- **FUZZ panel**, the pedal itself
  - MODEL: a selector knob with one position per model. There is 1 model now and 4 are
    planned (Si Face, Ge Face, Bender, Muff), so render 6 positions like WahLab's model knob.
  - The model's own knobs, labelled by role: VOLUME, FUZZ, TONE. Fuzz Faces have only Volume
    and Fuzz, so TONE must be a layer of its own that the editor can hide. Knob labels
    printed in the art can't change with the model, so print them as roles. The editor draws
    a model's own name for a knob (ATTACK, SUSTAIN, LEVEL) where it differs.
- **OUTPUT panel**: LEVEL, a knob, -36 to +24 dB.
- **Display**: an empty dark glass window like WahLab's. The editor draws into it (the model
  name, input and output meters, and later the waveform).
- **Footswitch**: FUZZ ON/OFF, with its amber LED.
- **Quality** stays in the settings panel (the gear), as in WahLab: no control on the pedal.

## What to deliver

`plugins/fuzzlab/plugin/art/release/` (committed) and `preview/` (not committed), in the same
format as WahLab's art:
- `background.jpg`
- for each knob, 64 frames (release) or 16 (preview) over -135..+135 degrees
- the model knob's positions
- the toggle's 3 positions
- the footswitch's frames, pressed and lit
- a `manifest.json` with each layer's rect and frame count, and the inputs' sha256

Layer names follow the parameter IDs (`plugin/Parameters.h`):
`knob_volume`, `knob_fuzz`, `knob_tone`, `knob_guitarvol`, `knob_input`, `knob_output`,
`knob_model`, `toggle_source`, `footswitch_fuzz`.

Then `plugins/fuzzlab/CMakeLists.txt` gets the same art check and binary data as WahLab's, and
the editor is rebuilt on the art.
