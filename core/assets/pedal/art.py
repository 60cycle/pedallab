"""The editor's art: the scene rendered as a background and, per animated control, a patch per
frame, exported with manifest.json to what the plugin embeds."""
import hashlib
import inspect
import json
import math
import os
import shutil
import sys
from pathlib import Path

import bpy
from mathutils import Vector

from .controls import KNOB_R, set_lit, set_toggle
from .layout import mm
from .model import build
from .stage import camera, render, stage, workbench

HERE = os.path.dirname(os.path.abspath(__file__))

# Two qualities, each in folders of its own so neither overwrites the other: the renders in
# out/<quality>/, and what the plugin embeds (JPEGs and manifest.json) in plugin/art/<quality>/.
# CMake's per-plugin art option picks which one a build embeds; release is the default and what ships.
# A run does nothing when plugin/art/<quality> was already rendered from the current art_inputs(layout).
ART = {
    # Workbench greybox (flat greys, no textures or lights), half size, 16 frames for the rocker
    # and each continuous knob: about a minute. For working on the pedal; not committed.
    "preview": {"width": 1920, "sweep_frames": 16},
    # Cycles at full size, PEDAL_FRAMES and KNOB_FRAMES: hours. Committed. A run picks up where
    # the last one stopped.
    "release": {"width": 3840, "sweep_frames": None, "samples": 128},
}
JPEG_QUALITY = 90
PEDAL_FRAMES = 64          # release art; preview uses its sweep_frames
KNOB_FRAMES = 64           # every continuous knob (each variant of one)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def feather_px():
    """Soft patch edge in pixels, proportional to the art's size."""
    return round(10 * bpy.context.scene.render.resolution_x / 1580 / 1.5)


def pixel_rect(points, pad_px):
    """Bounding rect in final pixels (top-left origin) of world points, padded."""
    from bpy_extras.object_utils import world_to_camera_view

    sc = bpy.context.scene
    W, H = sc.render.resolution_x, sc.render.resolution_y
    xs, ys = [], []
    for p in points:
        c = world_to_camera_view(sc, sc.camera, Vector(p))
        xs.append(c.x * W)
        ys.append((1 - c.y) * H)
    x0 = max(0, int(min(xs) - pad_px))
    y0 = max(0, int(min(ys) - pad_px))
    x1 = min(W, int(max(xs) + pad_px + 1))
    y1 = min(H, int(max(ys) + pad_px + 1))
    return [x0, y0, x1 - x0, y1 - y0]


def world_corners(objs):
    pts = []
    dg = bpy.context.evaluated_depsgraph_get()
    for o in objs:
        ev = o.evaluated_get(dg)
        for c in ev.bound_box:
            pts.append(tuple(ev.matrix_world @ Vector(c)))
    return pts


def render_patch(rect, path):
    """Render only rect (x, y, w, h; top-left origin) of the frame, cropped."""
    sc = bpy.context.scene
    W, H = sc.render.resolution_x, sc.render.resolution_y
    x, y, w, h = rect
    sc.render.use_border = True
    sc.render.use_crop_to_border = True
    # +0.5 px: Blender truncates border * size, so aim at pixel centres to get exactly w x h
    sc.render.border_min_x, sc.render.border_max_x = (x + 0.5) / W, (x + w + 0.5) / W
    sc.render.border_min_y, sc.render.border_max_y = (H - y - h + 0.5) / H, (H - y + 0.5) / H
    render(path)
    got = feather(path)
    assert got == (w, h), f"patch {path} is {got}, expected {(w, h)}"


def feather(path):
    import numpy as np

    im = bpy.data.images.load(path)
    w, h = im.size
    a = np.array(im.pixels[:], dtype=np.float32).reshape(h, w, 4)
    ramp = lambda n: np.clip(np.minimum(np.arange(n), np.arange(n)[::-1]) / feather_px(), 0, 1)
    a[:, :, 3] *= np.outer(ramp(h), ramp(w))
    im.pixels = a.ravel()
    im.filepath_raw = path
    im.file_format = "PNG"
    im.save()
    bpy.data.images.remove(im)
    return (w, h)


def bake_modifiers():
    """Bake the static bevels once before rendering the animation layers."""
    dg = bpy.context.evaluated_depsgraph_get()
    for ob in [o for o in bpy.data.objects if o.type == "MESH" and o.modifiers]:
        me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
        ob.modifiers.clear()
        ob.data = me
    for ob in [o for o in bpy.data.objects if o.name.startswith("recess_cutter")]:
        bpy.data.objects.remove(ob)


def crop_patch(full, rect, path):
    """Cut rect (x, y, w, h; top-left origin) out of a full-frame pixel array and save it feathered."""
    import numpy as np

    H = full.shape[0]
    x, y, w, h = rect
    a = full[H - y - h:H - y, x:x + w].copy()          # Blender pixel rows run bottom-up
    ramp = lambda n: np.clip(np.minimum(np.arange(n), np.arange(n)[::-1]) / feather_px(), 0, 1)
    a[:, :, 3] *= np.outer(ramp(h), ramp(w))
    im = bpy.data.images.new("patch", w, h, alpha=True)
    im.pixels = a.ravel()
    im.filepath_raw = path
    im.file_format = "PNG"
    im.save()
    bpy.data.images.remove(im)


def art_inputs(layout):
    """What the art is rendered from, each file with its sha256: the lab's script, the modules of
    this package it loaded, the textures and the rocker's module. Paths are relative to the lab's
    assets/pedal directory, as read by CMake."""
    folder = Path(layout.script).resolve().parent
    files = [Path(layout.script)]
    files += sorted(Path(m.__file__) for name, m in list(sys.modules.items())
                    if name == "pedal" or name.startswith("pedal."))
    files.extend(Path(HERE) / name for name in ("tex_base.jpg", "tex_floor.jpg", "tex_scratch.jpg"))
    if layout.rocker:
        files.append(Path(inspect.getmodule(layout.rocker).__file__))
    return {Path(os.path.relpath(f, folder)).as_posix(): hashlib.sha256(f.read_bytes()).hexdigest()
            for f in files}


class Renders:
    """The renders of one quality, in out/<quality>/. A resumed run of the same inputs keeps what
    an earlier run finished (done.txt lists it); anything else starts from an empty folder."""

    def __init__(self, out, quality, inputs, resume):
        self.dir = os.path.join(out, quality)
        self.log = os.path.join(self.dir, "done.txt")
        stamp = os.path.join(self.dir, "inputs.json")
        same = False
        if resume and os.path.exists(stamp) and os.path.exists(self.log):
            with open(stamp) as f:
                same = json.load(f) == inputs
        if same:
            with open(self.log) as f:
                self.done = set(f.read().split())
        else:
            shutil.rmtree(self.dir, ignore_errors=True)
            os.makedirs(self.dir)
            with open(stamp, "w") as f:
                json.dump(inputs, f, indent=2)
            self.done = set()

    def path(self, name):
        return os.path.join(self.dir, name)

    def has(self, name):
        return name in self.done

    def mark(self, name):
        self.done.add(name)
        with open(self.log, "a") as f:
            f.write(name + "\n")


def export_art(renders, man, dst):
    """The renders as the plugin embeds them, in dst: JPEGs (the editor feathers patch edges
    itself) and manifest.json, written last."""
    shutil.rmtree(dst, ignore_errors=True)
    os.makedirs(dst)
    sc = bpy.data.scenes.new("export")   # a fresh scene: none of the render's colour settings
    view = sc.view_settings
    view.view_transform = "Standard"     # the PNGs already include the render look
    view.look = "None"
    view.exposure = 0.0
    view.gamma = 1.0
    settings = sc.render.image_settings
    settings.file_format = "JPEG"
    settings.color_mode = "RGB"
    settings.quality = JPEG_QUALITY

    def to_jpeg(src, out):
        im = bpy.data.images.load(renders.path(src))
        im.alpha_mode = "NONE"   # patches carry a feathered alpha; keep plain RGB
        im.save_render(os.path.join(dst, out), scene=sc)
        bpy.data.images.remove(im)

    to_jpeg("background.png", "background.jpg")
    for name, layer in man["layers"].items():
        for i in range(layer.get("frames", 0)):
            to_jpeg(f"{name}/{i:03d}.png", f"{name}_{i:03d}.jpg")
    bpy.data.scenes.remove(sc)
    with open(os.path.join(dst, "manifest.json"), "w") as f:
        json.dump(man, f, indent=2)
    total = sum(os.path.getsize(os.path.join(dst, f)) for f in os.listdir(dst))
    print(f"EXPORTED {len(os.listdir(dst))} files, {total / 1e6:.1f} MB -> {dst}")


def art_scene(layout, cfg, release):
    """The scene for one quality: built, lit, framed, its modifiers baked, at the art's size.
    Returns build()'s controls and rocker pivot."""
    clear_scene()
    controls, pivot = build(layout)
    stage()
    camera(layout)
    bake_modifiers()
    sc = bpy.context.scene
    scale = cfg["width"] / layout.frame_size[0]
    sc.render.resolution_x = round(sc.render.resolution_x * scale)
    sc.render.resolution_y = round(sc.render.resolution_y * scale)
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    sc.render.image_settings.color_mode = "RGBA"
    sc.render.use_persistent_data = release
    if release:
        sc.cycles.samples = cfg["samples"]
        sc.cycles.adaptive_threshold = 0.03
    else:
        workbench()
        if not pivot or layout.rear_jacks:  # Keep the thin panel inks distinct in the Workbench depth buffer.
            sc.camera.data.clip_end = 4.0
        sc.display.render_aa = "FXAA"
    return controls, pivot


# A layer: (name, patch rect, frame count, a function posing frame i, what else the manifest says).
def pedal_layer(layout, pivot, frames, px_per_mm):
    """The rocker: the patch covers it at both ends of its travel, plus its shadow."""
    rocker_objs = [o for o in pivot.children if not o.hide_render]
    pts = []
    for p in (0.0, 1.0):
        layout.rocker.set_pedal(pivot, p)
        bpy.context.view_layer.update()
        pts += world_corners(rocker_objs)
    pad = getattr(layout.rocker, "SHADOW_MM", 14)
    return ("pedal", pixel_rect(pts, pad * px_per_mm), frames,
            lambda i: layout.rocker.set_pedal(pivot, i / (frames - 1)),
            {"param": "pedal", "note": "frame 0 = heel down, last = toe down"})


def knob_layer(name, frames, a0, a1, px_per_mm, variants=()):
    """A knob: the patch covers it plus its shadow (the printed scale around it doesn't move). A
    knob with variants (custom_knob) has a full sweep of each in turn, the others hidden, and then
    one frame of the bare spot, none of them there, for the editor to tape over."""
    root = bpy.data.objects[name]
    x, y, z = root.location
    reach = KNOB_R + 4 * mm
    rect = pixel_rect([(x - reach, y - reach, z), (x + reach, y + reach, z), (x, y, z + 24 * mm)],
                      8 * px_per_mm)
    groups = [part.children_recursive for part in variants]

    def pose(i):
        variant, step = divmod(i, frames)   # variant len(groups): the bare spot
        root.rotation_euler = (0, 0, -math.radians(a0 + (a1 - a0) * step / (frames - 1)))
        for j, objects in enumerate(groups):
            for obj in objects:
                obj.hide_render = j != variant

    info = {"angle": [a0, a1]}
    if not groups:
        return name, rect, frames, pose, info
    info["variants"] = [part.name for part in variants]
    info["bare"] = frames * len(groups)
    return name, rect, info["bare"] + 1, pose, info


def toggle_layer(name, positions, note, px_per_mm):
    """A toggle: up, the centre if it has one, and down, with the matching LED lit."""
    bat = bpy.data.objects[name]
    leds = [bpy.data.objects[f"led_{name}_{i}"] for i in range(positions)]
    x, y, z = bat.location
    r = 15 * mm

    def pose(i):
        set_toggle(bat, 2 * i / (positions - 1) - 1)
        for k, led in enumerate(leds):
            set_lit(led, k == i)

    return (name, pixel_rect([(x - r, y - r, z), (x + 19 * mm, y + r, z + 12 * mm)], 5 * px_per_mm),
            positions, pose, {"note": note})


def switch_layer(name, px_per_mm):
    """A footswitch: each travel step has an unlit and a lit frame. Only the plunger moves."""
    led = bpy.data.objects["led_" + name]
    plunger = bpy.data.objects["footswitch_" + name]
    x, y, z = plunger.location

    def pose(i):
        set_lit(led, bool(i % 2))
        plunger.delta_location.z = -0.95 * mm * (i // 2)

    return ("footswitch_" + name, pixel_rect([(x - 11 * mm, y - 11 * mm, z - 8 * mm),
                                              (x + 11 * mm, y + 19 * mm, z + 6 * mm)], 5 * px_per_mm),
            10, pose, {"note": "five travel steps, off / on at each step"})


def animated_layers(layout, controls, pivot, px_per_mm, sweep_frames):
    """Every animated layer, and a function posing the background: the rocker at mid, the knobs as
    built, the toggles at index 1, the switches up and off."""
    continuous, stepped, toggle_specs, switch_names = controls
    layers = []
    if pivot:
        layers.append(pedal_layer(layout, pivot, sweep_frames or PEDAL_FRAMES, px_per_mm))
    for name, rng, variants in continuous:
        layers.append(knob_layer(name, sweep_frames or KNOB_FRAMES, -rng, rng, px_per_mm, variants))
    for name, steps, rng in stepped:
        layers.append(knob_layer(name, steps, -rng, rng, px_per_mm))
    toggles = [toggle_layer(*spec, px_per_mm) for spec in toggle_specs]
    switches = [switch_layer(name, px_per_mm) for name in switch_names]
    layers += toggles + switches
    built_angle = {l[0]: bpy.data.objects[l[0]].rotation_euler.copy()
                   for l in layers if l[0].startswith("knob_")}

    def rest():
        if pivot:
            layout.rocker.set_pedal(pivot, 0.5)
        for _, _, _, pose, info in layers:
            if "variants" in info:
                pose(0)   # the first variant shown
        for name, rot in built_angle.items():
            bpy.data.objects[name].rotation_euler = rot
        for _, _, _, pose, _ in toggles:
            pose(1)
        for _, _, _, pose, _ in switches:
            pose(0)

    return layers, rest


def render_preview(layers, renders):
    """One full render per frame, every layer posed at once (the patches don't overlap), and
    each patch cropped from it."""
    import numpy as np

    full_path = renders.path("_full.png")
    for i in range(max(l[2] for l in layers)):
        for name, rect, frames, pose, extra in layers:
            pose(min(i, frames - 1))
        render(full_path)
        im = bpy.data.images.load(full_path)
        full = np.empty((im.size[1], im.size[0], 4), dtype=np.float32)
        im.pixels.foreach_get(full.ravel())
        bpy.data.images.remove(im)
        for name, rect, frames, pose, extra in layers:
            if i < frames:
                crop_patch(full, rect, renders.path(f"{name}/{i:03d}.png"))
    os.remove(full_path)


def render_release(layout, layers, rest, renders, cfg):
    """Each patch rendered on its own, only its border region, skipping what is done; then
    WahLab's rocker gets a second, reflection pass blended in."""
    sc = bpy.context.scene
    original_camera = sc.camera.matrix_world.copy()
    reflections = hasattr(layout.rocker, "stage_reflections")
    for name, rect, frames, pose, extra in layers:
        todo = [i for i in range(frames) if not renders.has(f"{name}/{i:03d}.png")]
        if not todo:
            continue
        # A true overhead projection keeps the knob index straight over its skirt.
        sc.camera.matrix_world = original_camera.copy()
        if name.startswith("knob_"):
            sc.camera.location = (*layout.target.xy, layout.target.z + layout.camera_distance)
            sc.camera.rotation_euler = (0, 0, 0)
        for i in todo:
            pose(i)
            render_patch(rect, renders.path(f"{name}/{i:03d}.png"))
            if name != "pedal" or not reflections:
                renders.mark(f"{name}/{i:03d}.png")
        rest()
    sc.camera.matrix_world = original_camera.copy()

    if reflections:
        name, rect, frames, pose, _ = layers[0]
        todo = [i for i in range(frames) if not renders.has(f"{name}/{i:03d}.png")]
        if todo:
            layout.rocker.stage_reflections()
            second = renders.path("stage.png")
            sc.cycles.samples = max(4, cfg["samples"] // 2)
            for i in todo:
                pose(i)
                render_patch(rect, second)
                layout.rocker.blend_reflections(renders.path(f"{name}/{i:03d}.png"), second)
                renders.mark(f"{name}/{i:03d}.png")


def display_layer(layout):
    """The display glass's bounds and corner radius, for the editor to draw on."""
    _, _, width, height = layout.display
    half = ((width - 6 * mm) / 2, (height - 6 * mm) / 2)
    x, y, z = bpy.data.objects["display_glass"].location
    rect = pixel_rect([(x - half[0], y - half[1], z), (x + half[0], y + half[1], z)], 0)
    return {"rect": rect, "radius": round(rect[2] * layout.glass_radius / (2 * half[0]), 1)}


def art(layout, quality):
    """The editor's art at one quality (see ART): background, one patch per animated control and
    frame, and manifest.json, rendered into out/<quality>/ and exported to plugin/art/<quality>/.
    Preview renders every frame once in full and crops all patches from it; release renders each
    patch on its own, and resumes."""
    cfg = ART[quality]
    release = quality == "release"
    folder = Path(layout.script).resolve().parent
    dst = folder.parents[1] / "plugin" / "art" / quality
    inputs = art_inputs(layout)
    try:
        with open(os.path.join(dst, "manifest.json")) as f:
            current = json.load(f).get("inputs")
    except (OSError, ValueError):
        current = None
    if current == inputs:
        print(f"ART {quality}: up to date ({dst})")
        return
    renders = Renders(folder / "out", quality, inputs, resume=release)

    controls, pivot = art_scene(layout, cfg, release)
    sc = bpy.context.scene
    cam_dist = (sc.camera.location - layout.target).length
    px_per_mm = sc.render.resolution_y / (36 / 200 * cam_dist * 1000)   # at deck height
    # height_mm: the frame's real height, so the editor opens every pedal at the same scale;
    # layout_width: the pixels the editor's layout units span, the frame without extra_width
    man = {"size": [sc.render.resolution_x, sc.render.resolution_y], "layout_width": cfg["width"],
           "height_mm": round(sc.render.resolution_y / px_per_mm, 1), "quality": quality, "inputs": inputs,
           "layers": {}}
    layers, rest = animated_layers(layout, controls, pivot, px_per_mm, cfg["sweep_frames"])

    rest()
    sc.render.use_border = False
    if not renders.has("background.png"):
        render(renders.path("background.png"))
        renders.mark("background.png")
    for name, rect, frames, pose, extra in layers:
        os.makedirs(renders.path(name), exist_ok=True)
        man["layers"][name] = {"rect": rect, "frames": frames, **extra}
    if release:
        render_release(layout, layers, rest, renders, cfg)
    else:
        render_preview(layers, renders)
    man["layers"]["display"] = display_layer(layout)

    with open(renders.path("manifest.json"), "w") as f:
        json.dump(man, f, indent=2)
    export_art(renders, man, dst)
