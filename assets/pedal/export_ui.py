"""Turns the final renders (out/final, from `build_pedal.py -- final`) into the editor's
embedded assets in plugin/ui: JPEGs (the editor feathers patch edges itself) + manifest.json.

  blender -b -P assets/pedal/export_ui.py
"""

import json
import os
import shutil

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "out", "final")
DST = os.path.normpath(os.path.join(HERE, "..", "..", "plugin", "ui"))
QUALITY = 90


def to_jpeg(src, dst):
    im = bpy.data.images.load(src)
    im.alpha_mode = "NONE"   # patches carry a feathered alpha; the editor feathers itself, keep plain RGB
    sc = bpy.context.scene
    # The PNGs already include the render look. A partial export can run in
    # the same scene as the render and inherit its AgX contrast settings.
    view = sc.view_settings
    view.view_transform = "Standard"
    view.look = "None"
    view.exposure = 0.0
    view.gamma = 1.0
    s = sc.render.image_settings
    s.file_format = "JPEG"
    s.color_mode = "RGB"
    s.quality = QUALITY
    im.save_render(dst, scene=sc)
    bpy.data.images.remove(im)


def main():
    man = json.load(open(os.path.join(SRC, "manifest.json")))
    if os.path.isdir(DST):
        shutil.rmtree(DST)
    os.makedirs(DST)
    to_jpeg(os.path.join(SRC, "background.png"), os.path.join(DST, "background.jpg"))
    for name, layer in man["layers"].items():
        for i in range(layer.get("frames", 0)):
            to_jpeg(os.path.join(SRC, name, f"{i:03d}.png"), os.path.join(DST, f"{name}_{i:03d}.jpg"))
    with open(os.path.join(DST, "manifest.json"), "w") as f:
        json.dump(man, f, indent=2)
    total = sum(os.path.getsize(os.path.join(DST, f)) for f in os.listdir(DST))
    print(f"EXPORTED {len(os.listdir(DST))} files, {total / 1e6:.1f} MB -> {DST}")


main()
