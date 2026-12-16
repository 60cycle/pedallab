"""The controls: knobs, toggles, LEDs and footswitches, and build_controls(), which lays a lab's
out on the deck with their printed panels, scales and names."""
import math
from types import SimpleNamespace

import bmesh
import bpy
from mathutils import Vector

from .geometry import assign, cylinder, label, label_left, lathe, mesh_obj, print_line, print_ticks, rounded_box
from .layout import mm
from .materials import Nodes, mat_led, mat_plain

PANEL_TITLE_DY = 7.5 * mm                              # panel names: this far below the panel's top
KNOB_R = 12 * mm          # flange radius of every knob
KNOB_RANGE = 135          # deg each side of a continuous knob's travel
MODEL_STEPS = 6             # one per model, -120 .. +120 deg
MODEL_RANGE = 120
TOGGLE_TILT = 30          # deg each side for the Source toggle


def knob(name, x, y, z, r, angle, M):
    """Scalloped grip, parallel-sided paint stripe and turned aluminium cap."""
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z)
    black = mat_plain("Bakelite", (0.007, 0.008, 0.011), 0.205)
    # radius, height, scallop depth
    profile = [
        (0, 0, 0),
        (0.98, 0, 0),
        (1, 0.025, 0),
        (1, 0.12, 0),
        (0.986, 0.147, 0),
        (0.84, 0.186, 0),
        (0.82, 0.206, 0.025),
        (0.814, 0.235, 0.087),
        (0.8, 1.04, 0.087),
        (0.797, 1.075, 0.087),
        (0.78, 1.099, 0.087),
        (0.755, 1.11, 0.087),
        (0.58, 1.126, 0),
        (0.54, 1.124, 0),
        (0.524, 1.105, 0),
        (0, 1.105, 0),
    ]
    bm = bmesh.new()
    rings = []
    for j in range(256):
        a = j * math.tau / 256
        scallop = max(0, -math.cos(8 * a) * 0.75 + 0.25) ** 1.4
        rings.append(
            [
                bm.verts.new(
                    (
                        r * (rad - depth * scallop) * math.sin(a),
                        r * (rad - depth * scallop) * math.cos(a),
                        r * h,
                    )
                )
                for rad, h, depth in profile
            ]
        )
    for j in range(256):
        for k in range(len(profile) - 1):
            f = bm.faces.new((rings[j - 1][k], rings[j][k], rings[j][k + 1], rings[j - 1][k + 1]))
            f.smooth = True

    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    # Parallel cuts preserve constant width across the sloping skirt.
    half = 0.64 * mm
    for side in (-1, 1):
        bmesh.ops.bisect_plane(
            bm,
            geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
            plane_co=(half * side, 0, 0),
            plane_no=(1, 0, 0),
            dist=1e-8,
        )
    for f in bm.faces:
        p = f.calc_center_median()
        if abs(p.x) < half and p.y > 0.515 * r and p.z > 0.01 * r:
            f.material_index = 1
    body = mesh_obj(name + "grip", bm)
    body.data.materials.append(black)
    body.data.materials.append(M["paint"])
    body.parent = root
    metal = mat_plain("Turned aluminium", (0.78, 0.77, 0.75), 0.34, 1.0)
    n = Nodes(metal)
    # Concentric tool marks around the spindle axis. The studio lights determine
    # the highlight, even as the mesh turns under them.
    tangent = n.new("ShaderNodeTangent")
    tangent.direction_type = "RADIAL"
    tangent.axis = "Z"
    next(i for i in n.bsdf.inputs if i.name in ("Anisotropic", "Anisotropic IOR Level")).default_value = 0.8
    n.link(tangent.outputs["Tangent"], n.bsdf.inputs["Tangent"])
    rings = n.new("ShaderNodeTexWave", Scale=1500)
    rings.wave_type = "RINGS"
    rings.rings_direction = "Z"
    n.link(n.new("ShaderNodeTexCoord").outputs["Object"], rings.inputs["Vector"])
    bump = n.new("ShaderNodeBump", Strength=0.25, Distance=0.004 * mm)
    n.link(rings.outputs["Fac"], bump.inputs["Height"])
    n.link(bump.outputs["Normal"], n.bsdf.inputs["Normal"])
    cap = cylinder(name + "cap", r * 0.514, r * 0.032, (0, 0, 1.112 * r), verts=128)
    for f in cap.data.polygons:
        f.use_smooth = False
    bev = cap.modifiers.new("lip", "BEVEL")
    bev.width = 0.12 * mm
    bev.segments = 3
    assign(cap, metal)
    cap.parent = root
    root.rotation_euler = (0, 0, -math.radians(angle))
    return root


def toggle(x, y, z, pos, M, name="toggle_source"):
    """Cream-tipped three-way toggle with a fixed knurled retaining ring.
    pos -1 / 0 / +1 = up (toe, BUF) / centre (SC) / down (heel, HB)."""
    nickel = mat_plain("satin nickel", (0.66, 0.59, 0.46), 0.27, 0.91)
    ivory = mat_plain("cream plastic", (0.94, 0.775, 0.47), 0.285)

    def part(label, path, mat, parent=None, knurl=False):
        ob = lathe(label, [(a * mm, b * mm) for a, b in path], 160)
        if knurl:
            for v in ob.data.vertices:
                if v.co.xy.length > 0.006:
                    if round(math.atan2(v.co.y, v.co.x) * 80 / math.pi) % 2:
                        v.co.x *= 0.967
                        v.co.y *= 0.967
        if parent:
            ob.parent = parent
        else:
            ob.location = (x, y, z)
        assign(ob, mat)

    part("washer", [(0, 0), (7.7, 0), (7.95, 0.15), (7.95, 0.65), (7.75, 0.8), (0, 0.8)], M["alu"])
    part(
        "knurl",
        [(0, 0.8), (6.3, 0.8), (6.65, 1.1), (6.65, 2.95), (6.35, 3.2), (5.0, 3.2), (4.7, 3), (0, 3)],
        nickel,
        knurl=True,
    )
    p = [(3.12, 2.9), (4.45, 2.9)]
    for i in range(5):
        h = 3.1 + i * 0.57
        p.extend([(4.28, h), (4.55, h + 0.24), (4.3, h + 0.5)])
    part("thread", p + [(4.12, 6.12), (3.25, 6.12), (3.05, 5.9), (3.12, 2.9)], nickel)
    part("socket", [(0, 3), (3.16, 3), (3.16, 5.5), (0, 5.5)], M["feet"])
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z + 5.3 * mm)
    part("pivot", [(0, -1), (2.65, -0.3), (2.58, 0.65), (2.2, 1.5), (1.6, 2), (1.6, 5), (0, 5)], nickel, root)
    part(
        "cream tip",
        [
            (0, 3.35),
            (2.06, 3.35),
            (2.34, 3.6),
            (2.48, 4.1),
            (3.25, 11.8),
            (3.28, 12.7),
            (3.14, 13.55),
            (2.82, 14.24),
            (2.28, 14.84),
            (1.5, 15.3),
            (0.75, 15.49),
            (0, 15.54),
        ],
        ivory,
        root,
    )
    set_toggle(root, pos)
    return root


def set_toggle(root, pos):
    # rotating about X by a negative angle tips the bat toward +Y (the toe, up on screen)
    root.rotation_euler = (math.radians(TOGGLE_TILT * pos), 0, 0)


def indicator(name, x, y, z, M):
    """Small amber LED in a dark bezel, with its own material so it can be lit per frame."""
    ring = cylinder(name + "_bezel", 2.6 * mm, 1.2 * mm, (x, y, z + 0.6 * mm), verts=32)
    assign(ring, M["feet"])
    bpy.ops.mesh.primitive_uv_sphere_add(radius=1.7 * mm, location=(x, y, z + 1.0 * mm))
    led = bpy.context.object
    led.name = name
    led.scale.z = 0.6
    bpy.ops.object.shade_smooth()
    m = mat_led()
    m.name = name
    assign(led, m)
    set_lit(led, False)
    return led


def set_lit(led, on):
    b = led.active_material.node_tree.nodes["Principled BSDF"]
    b.inputs["Emission Strength"].default_value = 6.0 if on else 0.0
    b.inputs["Base Color"].default_value = (1.0, 0.45, 0.08, 1) if on else (0.12, 0.06, 0.015, 1)


def footswitch(name, x, y, height):
    """Mount the washer and threaded collar on the deck. Parent only the plunger to the moving root."""
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, height)
    metal = mat_plain("Nickel", (0.69, 0.61, 0.49), 0.22, 0.96)
    face = mat_plain("Brushed", (0.32, 0.30, 0.27), 0.4, 0.91)
    n = face.node_tree
    noise = n.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 90
    b = n.nodes.new("ShaderNodeBump")
    b.inputs["Distance"].default_value = 0.000027
    n.links.new(noise.outputs[0], b.inputs["Height"])
    n.links.new(b.outputs[0], n.nodes["Principled BSDF"].inputs["Normal"])

    def disc(r, z, h, m, e=0.15, v=96):
        o = cylinder("part", r * mm, h * mm, (0, 0, (z + h / 2) * mm), verts=v)
        assign(o, m)
        o.location += Vector((x, y, height))
        for f in o.data.polygons:
            f.use_smooth = False
        mod = o.modifiers.new("edge", "BEVEL")
        mod.width = e * mm
        mod.segments = 5
        mod.harden_normals = True
        o.modifiers.new("Normals", "WEIGHTED_NORMAL")
        return o

    disc(9.05, 0, 0.62, mat_plain("Nickel washer", (0.66, 0.64, 0.59), 0.29, 0.94), 0.14)
    disc(8.7, 0.62, 2.13, metal, 0.3, 6).rotation_euler.z = 0.28
    profile = [(4.23, 2.7), (5.85, 2.7)]
    for i in range(6):
        z = 2.8 + 0.65 * i
        profile.extend([(5.82, z), (6.1, z + 0.23), (6.1, z + 0.35), (5.82, z + 0.58)])
    profile.extend([(5.72, 6.85), (5.3, 7), (4.34, 7), (4.23, 6.85), (4.23, 2.7)])
    o = lathe("guide", [(r * mm, z * mm) for r, z in profile])
    assign(o, metal)
    o.location = (x, y, height)
    for f in o.data.polygons:
        f.use_smooth = True
    disc(4.21, 2.75, 0.4, mat_plain("seal", (0.01, 0.01, 0.01), 0.7))
    moving = [
        disc(3.97, -1, 12.5, metal),
        disc(5.18, 11.4, 4.7, metal, 0.48),
        disc(4.68, 16.08, 0.04, face, 0.015),
    ]

    for obj in moving:
        obj.location -= root.location
        obj.parent = root
    return root


def build_controls(layout, M, deck_top):
    continuous, stepped, toggles, switches = [], [], [], []
    paint = M["paint"]
    ink = mat_plain("panel_ink", (0.03, 0.03, 0.032), 0.9)   # matte: must not mirror the softbox
    ink.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.15
    z = deck_top
    TITLE, TITLE_DY = 4.4 * mm * layout.print_height, 22.5 * mm - layout.label_lift    # every control's name: same size, just under the end values
    END, TICK_R = 3.0 * mm * layout.print_height, 17 * mm

    def title(text, x, y):
        label(text, x, y - TITLE_DY, z, TITLE, paint).scale.x = 1 / layout.print_height

    def cont_knob(name, text, x, y, lo, hi, angle=-KNOB_RANGE):
        """Continuous knob: 11 ticks over -135..+135 and the end values."""
        continuous.append(name)
        knob(name, x, y, z, KNOB_R, angle, M)
        print_ticks(x, y, z, TICK_R, 11, -KNOB_RANGE, KNOB_RANGE, paint)
        for t, a in ((lo, -140), (hi, 140)):
            ar = math.radians(a)
            label(t, x + 22.5 * mm * math.sin(ar), y + 22.5 * mm * math.cos(ar) - 1.0 * mm + layout.label_lift, z, END, paint)
        title(text, x, y)

    def step_knob(name, text, x, y, steps, rng, names=None, *, dots=True):
        """Stepped knob: one mark per position, optionally named."""
        stepped.append((name, steps, rng))
        knob(name, x, y, z, KNOB_R, -rng, M)
        print_ticks(x, y, z, TICK_R, steps, -rng, rng, paint, dots=dots)
        for i, t in enumerate(names or ()):
            a = math.radians(-rng + 2 * rng * i / (steps - 1))
            label(t, x + 23.5 * mm * math.sin(a), y + 23.5 * mm * math.cos(a) - 0.8 * mm, z, END, paint)
        title(text, x, y)

    def three_way(name, text, x, y, names):
        """Vertical 3-way toggle with an LED for each position and a printed line to it; the
        group is centred on x (the toggle sits left of it, the LEDs and names right)."""
        toggles.append((name, 3, " / ".join(names)))
        tx = x - 9 * mm
        toggle(tx, y, z, 0, M, name)
        for i, (t, dy) in enumerate(zip(names, (10.5 * mm, 0.0, -10.5 * mm))):
            lx, ly = tx + 15.5 * mm, y + dy
            print_line(tx + 6.5 * mm, y + dy * 0.35, lx - 3.2 * mm, ly, z, 0.35 * mm, paint)
            indicator(f"led_{name}_{i}", lx, ly, z, M)
            label_left(t, lx + 4.5 * mm, ly, z, END + 0.4 * mm * layout.print_height, paint)
        set_lit(bpy.data.objects[f"led_{name}_1"], True)
        title(text, x, y)

    def two_way(name, text, x, y):
        """Leave space to the right of both LEDs for model-dependent editor labels."""
        toggles.append((name, 2, "up / down"))
        tx = x - 13 * mm
        toggle(tx, y, z, 1, M, name)
        for i, dy in enumerate((7 * mm, -7 * mm)):
            lx, ly = tx + 15.5 * mm, y + dy
            print_line(tx + 6.5 * mm, y + dy * 0.35, lx - 3.2 * mm, ly, z, 0.35 * mm, paint)
            indicator(f"led_{name}_{i}", lx, ly, z, M)
        set_lit(bpy.data.objects[f"led_{name}_1"], True)
        title(text, x, y)

    def panel(text, x0, x1, y0, y1):
        """A printed panel: a slightly lighter field with a thin light outline, its name
        centred inside along the top."""
        w, h, cx, cy = x1 - x0, y1 - y0, (x0 + x1) / 2, (y0 + y1) / 2
        # thinner than the print on top (ticks and dots are 0.06 mm, labels from 0.03 mm up)
        line = rounded_box("panel_line_" + text, w, h, 0.01 * mm, layout.panel_radius, 0)
        line.location = (cx, cy, z)
        assign(line, paint)
        fill = rounded_box("panel_" + text, w - 0.8 * mm, h - 0.8 * mm, 0.02 * mm, layout.panel_radius - 0.4 * mm, 0)
        fill.location = (cx, cy, z)
        assign(fill, ink)
        # the name inside along the top, bigger than the control names and letter-spaced
        lab = label(text, cx, y1 - PANEL_TITLE_DY, z, 5.0 * mm * layout.print_height, paint)
        lab.scale.x = 1 / layout.print_height
        lab.data.space_character = 1.4

    def switch(name, text, x, y, mount=None):
        switches.append(name)
        surface = mount(x, y, z) if mount else z
        footswitch("footswitch_" + name, x, y, surface)
        indicator("led_" + name, x, y + 15 * mm, surface, M)
        label(text, x, y - 15 * mm, surface, TITLE, paint).scale.x = 1 / layout.print_height

    layout.controls(SimpleNamespace(panel=panel, cont_knob=cont_knob, step_knob=step_knob,
                                    three_way=three_way, two_way=two_way, switch=switch, paint=paint))
    DISPLAY_X, DISPLAY_Y, DISPLAY_W, DISPLAY_H = layout.display
    # display window (JUCE draws on the glass)
    bez = rounded_box("display_bezel", DISPLAY_W, DISPLAY_H, 1.6 * mm, layout.panel_radius, 0.6 * mm)
    bez.location = (DISPLAY_X, DISPLAY_Y, z)
    assign(bez, M["chrome"])
    inner = rounded_box("display_inner", DISPLAY_W - 3 * mm, DISPLAY_H - 3 * mm, 1.7 * mm, max(3 * mm, layout.panel_radius - 1.5 * mm), 0.3 * mm)
    inner.location = (DISPLAY_X, DISPLAY_Y, z)   # thin black lip between the chrome and the glass
    assign(inner, M["knob"])
    glass = rounded_box("display_glass", DISPLAY_W - 6 * mm, DISPLAY_H - 6 * mm, 1.8 * mm, layout.glass_radius, 0.3 * mm)
    glass.location = (DISPLAY_X, DISPLAY_Y, z)
    assign(glass, M["glass"])
    return continuous, stepped, toggles, switches
