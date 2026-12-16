"""The pedal every PedalLab plugin shows: a Blender scene built from a lab's Layout, and the
layered art its editor draws. A lab's plugins/<lab>/assets/pedal/build_pedal.py describes its
pedal and calls main(); run it in Blender:

    blender -b -P plugins/<lab>/assets/pedal/build_pedal.py -- art preview|release
    blender -P plugins/<lab>/assets/pedal/build_pedal.py -- scene [pedal]

    layout.py      units, the casting's dimensions, and the Layout a lab gives
    geometry.py    mesh helpers and what is printed on the deck
    materials.py   the shader-node helper and the materials
    controls.py    knobs, toggles, LEDs and footswitches, and laying them out
    model.py       the casting with its jacks, plugs and cables: build()
    expression.py  a freestanding expression pedal beside the pedal (PhaseLab's)
    stage.py       the studio: lights, world, floor, camera, and the greybox look
    art.py         the editor's art: the layers, their renders and the export
"""
import sys

import bpy

from . import art
from .model import build
from .stage import camera, stage


def open_scene(layout, p):
    """Build the UI scene in the open Blender window. Runs from a timer once the window exists:
    a startup script has no window context, and factory-resetting from the UI would close it."""
    win = bpy.context.window_manager.windows[0]
    area = next(a for a in win.screen.areas if a.type == "VIEW_3D")
    region = next(r for r in area.regions if r.type == "WINDOW")
    with bpy.context.temp_override(window=win, area=area, region=region):
        for coll in (bpy.data.objects, bpy.data.meshes, bpy.data.curves, bpy.data.materials,
                     bpy.data.lights, bpy.data.cameras, bpy.data.worlds):
            for block in list(coll):
                coll.remove(block)
        _, pivot = build(layout)
        if pivot:
            layout.rocker.set_pedal(pivot, p)
        stage()
        camera(layout)
        area.spaces.active.region_3d.view_perspective = "CAMERA"
    if "--quit" in sys.argv:   # smoke test
        print("SCENE OK", len(bpy.data.objects), "objects")
        bpy.ops.wm.quit_blender()
    return None


def main(layout):
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(args) == 2 and args[0] == "art" and args[1] in art.ART:   # art preview|release
        art.art(layout, args[1])
    elif args and args[0] == "scene":   # scene [pedal]: build the editor's scene and leave it open (run without -b)
        bpy.app.timers.register(lambda: open_scene(layout, float(args[1]) if len(args) > 1 else 0.5), first_interval=0.5)
    else:
        raise SystemExit("usage: build_pedal.py -- art preview|release, or -- scene [pedal]")
