"""The pedal's body: build() makes the casting with its feet, jacks and pockets, and adds the
plugs and cables in its jacks, a lab's controls and its rocker. Screws, elbow plugs and patch
leads for a rocker (expression.py) are here too."""
import math

import bpy
from mathutils import Vector

from .controls import build_controls
from .geometry import assign, cylinder, rounded_box
from .layout import DECK_H, DECK_SLOPE, FEET, mm
from .materials import mat_base, mat_chrome, mat_led, mat_plain, mat_rubber


def build(layout):
    TOP_X0, TOP_X1, TOP_Y0, TOP_Y1 = layout.top
    JACK_Y = layout.jack_y
    DECK_X0, DECK_X1 = TOP_X0 - DECK_SLOPE, TOP_X1 + DECK_SLOPE   # at the floor
    DECK_W = DECK_X1 - DECK_X0
    DECK_CX = (DECK_X0 + DECK_X1) / 2
    DECK_Y0, DECK_Y1 = TOP_Y0 - DECK_SLOPE, TOP_Y1 + DECK_SLOPE
    M = dict(base=mat_base(layout.colour), chrome=mat_chrome(), rubber=mat_rubber(),
             plate=mat_plain("bottom_plate", (0.35, 0.35, 0.36), 0.45, 1.0),
             feet=mat_plain("feet", (0.02, 0.02, 0.02), 0.8),
             nickel=mat_plain("nickel", (0.62, 0.6, 0.56), 0.25, 1.0),
             knob=mat_plain("knob_plastic", (0.015, 0.015, 0.015), 0.32),
             alu=mat_plain("aluminium", (0.55, 0.55, 0.56), 0.5, 1.0),
             paint=mat_plain("print_paint", (0.72, 0.71, 0.67), 0.6),
             glass=mat_plain("display_glass", (0.004, 0.005, 0.006), 0.04),
             led=mat_led(),
             cable=mat_plain("black PVC", (0.009, 0.009, 0.01), 0.39))

    deck_top = FEET + DECK_H
    deck_len = DECK_Y1 - DECK_Y0
    deck = rounded_box("deck", DECK_W, deck_len, DECK_H, layout.corner_radius, 3 * mm, top_inset=DECK_SLOPE)
    if layout.heel_flare:
        for v in deck.data.vertices:
            if v.co.z > DECK_H / 2 and v.co.y < 0:
                v.co.x += math.copysign(layout.heel_flare, v.co.x)
                v.co.y -= layout.heel_flare
    deck.location = (DECK_CX, (DECK_Y0 + DECK_Y1) / 2, FEET)
    assign(deck, M["base"])
    plate = rounded_box("bottom_plate", DECK_W - 3 * mm, deck_len - 3 * mm, 1.5 * mm, layout.corner_radius - 1.5 * mm, 0.5 * mm)
    plate.location = (DECK_CX, (DECK_Y0 + DECK_Y1) / 2, FEET - 1.5 * mm)
    assign(plate, M["plate"])
    for fx in (-1, 1):
        for fy in (DECK_Y0 + 30 * mm, DECK_Y1 - 30 * mm):
            f = cylinder("foot", 8 * mm, FEET - 1.5 * mm, (DECK_CX + fx * (DECK_W / 2 - 28 * mm), fy, (FEET - 1.5 * mm) / 2))
            assign(f, M["feet"])

    # Build rear plugs in the same local coordinates as a side plug, facing +Y.
    jack_in = DECK_SLOPE * 13 * mm / DECK_H
    edge = {-1: -DECK_X0 - jack_in, 1: DECK_X1 - jack_in}
    plugs = []
    pockets = []
    for sx in (-1, 1):
        parent = None
        if layout.rear_jacks:
            parent = bpy.data.objects.new("rear_jack", None)
            bpy.context.collection.objects.link(parent)
            parent.location = (DECK_CX + sx * (DECK_W / 2 - 60 * mm), DECK_Y1 - jack_in, 0)
            parent.rotation_euler.z = sx * math.pi / 2
            hw, jy = 0, 0
        else:
            hw, jy = edge[sx], JACK_Y
        plugs.append((sx, hw, jy, parent))
        pockets.append((sx * (hw + 10 * mm), jy, parent))
        x = sx * (hw + 0.5 * mm)
        j = cylinder("jack_nut", 7.5 * mm, 3 * mm, (x, jy, FEET + 13 * mm), rot=(0, math.pi / 2, 0), verts=6)
        assign(j, M["nickel"])
        h = cylinder("jack_hole", 4 * mm, 3.2 * mm, (x + sx * 0.2 * mm, jy, FEET + 13 * mm),
                     rot=(0, math.pi / 2, 0))
        assign(h, M["feet"])
        j.parent = h.parent = parent

    controls = build_controls(layout, M, deck_top)
    if layout.rear_jacks:
        pockets.append((edge[1] + 10 * mm, JACK_Y, None))  # side EXP
    for x, y, parent in pockets:
        pocket = rounded_box("recess_cutter", 22 * mm, 23 * mm, 25 * mm, 3 * mm, 2 * mm)
        pocket.parent = parent
        pocket.location = (x, y, FEET + 1 * mm)
        pocket.hide_render = True
        pocket.display_type = "WIRE"
        cut = deck.modifiers.new("Jack pocket", "BOOLEAN")
        cut.operation = "DIFFERENCE"
        cut.object = pocket
    bevel = deck.modifiers.new("Pocket lip", "BEVEL")
    bevel.width = 0.6 * mm
    bevel.segments = 3
    bevel.harden_normals = True
    deck.modifiers.new("Casting normals", "WEIGHTED_NORMAL")

    for sx, hw, jy, parent in plugs:
        guitar_cable(sx, hw, jy, FEET + 13 * mm, M, parent)

    pivot = layout.rocker.build(M) if layout.rocker else None
    return controls, pivot


def screw(x, y, z, M, parent=None):
    """Small Phillips head on a nickel washer."""
    for name, radius, depth, dz, material in (("washer", 2.8, 0.3, 0.15, "plate"),
                                               ("screw", 2.5, 0.8, 0.6, "nickel")):
        ob = cylinder(name, radius * mm, depth * mm, (x, y, z + dz * mm), verts=48)
        ob.parent = parent
        bevel = ob.modifiers.new("rim", "BEVEL")
        bevel.width, bevel.segments = 0.35 * mm, 3
        assign(ob, M[material])
    for angle in (45, 135):
        slot = rounded_box("slot", 3.3 * mm, 0.85 * mm, 0.2 * mm, 0.15 * mm, 0)
        slot.parent = parent
        slot.location = (x, y, z + 0.85 * mm)
        slot.rotation_euler.z = math.radians(angle)
        assign(slot, M["feet"])


def elbow(x, y, side, M, *, right_wall=False):
    """Low-profile plug on the back or right wall."""
    z = 19 * mm

    def position(across, out):
        dx, dy = (out, -across) if right_wall else (across, out)
        return (x + dx * mm, y + dy * mm, z)

    normal = (0, math.pi / 2, 0) if right_wall else (math.pi / 2, 0, 0)
    tangent = (math.pi / 2, 0, 0) if right_wall else (0, math.pi / 2, 0)

    for name, dy, radius, length, material, sides in (
            ("jack_nut", 1, 7.5, 5, "nickel", 6), ("insulator", 4, 5, 2, "feet", 48),
            ("plug", 7, 5.5, 5, "nickel", 48)):
        ob = cylinder(name, radius * mm, length * mm, position(0, dy), rot=normal, verts=sides)
        assign(ob, M[material])
    cap = rounded_box("plug_elbow", 16 * mm, 11 * mm, 13 * mm, 4 * mm, 2 * mm)
    cap.location = position(0, 12)
    cap.location.z -= 6.5 * mm
    if right_wall:
        cap.rotation_euler.z = -math.pi / 2
    assign(cap, M["nickel"])
    for offset, length, radius, material in ((11, 10, 5, "nickel"), (17, 3, 5.2, "plate"),
                                              (20, 3, 5, "nickel"), (24, 6, 4.2, "cable")):
        ob = cylinder("plug_sleeve", radius * mm, length * mm, position(side * offset, 12),
                      rot=tangent, verts=48)
        bevel = ob.modifiers.new("lip", "BEVEL")
        bevel.width, bevel.segments = 0.3 * mm, 3
        assign(ob, M[material])
    return [position(side * i, 12) for i in (18, 27)]


def guitar_cable(sx, hw, jy, jz, M, parent=None):
    """Straight 1/4" plug in the side jack; the cable leaves sideways, bends toward the toe
    (the amp) and settles on the floor. sx = -1 left (input), +1 right (output)."""

    def along_x(name, r, length, x0, mat, verts=48, bevel=0.0):
        ob = cylinder(name, r, length, (sx * (x0 + length / 2), jy, jz), rot=(0, math.pi / 2, 0), verts=verts)
        ob.parent = parent
        if bevel:
            b = ob.modifiers.new("b", "BEVEL")
            b.width, b.segments = bevel, 3
        assign(ob, mat)
        return ob

    x = hw + 0.5 * mm
    nickel = mat_plain("bright nickel", (0.68, 0.65, 0.59), 0.31, 0.84)
    grip = mat_plain("diamond grip", (0.48, 0.46, 0.43), 0.46, 0.68)
    rubber = M["cable"]

    def sleeve(offset, length, radius, material, bevel):
        along_x("nickel", radius * mm, length * mm, x + offset * mm, material, 96, bevel * mm)

    sleeve(1, 5, 4.7, nickel, 0.28)
    sleeve(4, 2, 6, nickel, 0.25)
    sleeve(6, 32, 6.45, nickel, 0.65)
    sleeve(37, 3, 4.45, nickel, 0.28)
    for t in (10, 30.5):
        sleeve(t, 0.45, 6.49, rubber, 0.07)
    sleeve(11, 19, 6.58, grip, 0.15)
    n = grip.node_tree

    def node(k):
        return n.nodes.new("ShaderNode" + k)

    tex = node("TexCoord")
    waves = []
    for sign in (-1, 1):
        dot = node("VectorMath")
        dot.operation = "DOT_PRODUCT"
        n.links.new(tex.outputs["Object"], dot.inputs[0])
        dot.inputs[1].default_value = (6800, 0, sign * 6800)
        wave = node("Math")
        wave.operation = "SINE"
        n.links.new(dot.outputs["Value"], wave.inputs[0])
        waves.append(wave)
    add = node("Math")
    for i, w in enumerate(waves):
        n.links.new(w.outputs[0], add.inputs[i])
    bump = node("Bump")
    bump.inputs["Distance"].default_value = 0.00008
    n.links.new(add.outputs[0], bump.inputs["Height"])
    n.links.new(bump.outputs[0], n.nodes["Principled BSDF"].inputs["Normal"])
    cu = bpy.data.curves.new("spring", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 0.43 * mm
    cu.bevel_resolution = 3
    sp = cu.splines.new("POLY")
    sp.points.add(640)
    for i, pt in enumerate(sp.points):
        u = i / 640
        a = u * 32 * math.pi
        pt.co = (
            sx * (x + (39 + 15 * u + 3 * u * u) * mm),
            jy + 3.86 * mm * math.cos(a),
            jz + 3.86 * mm * math.sin(a),
            1,
        )
    ob = bpy.data.objects.new("spring", cu)
    ob.parent = parent
    bpy.context.collection.objects.link(ob)
    assign(ob, nickel)
    pts = [
        (sx * (x + t * mm), jy + y * mm * (1 if sx < 0 else -0.78), z * mm)
        for t, y, z in [(38, 0, 19), (58, 0, 19), (80, 0, 19), (92, 1, 15), (111, 19, 3.35), (165, 66, 3.35)]
    ]
    cable(pts, rubber, sx).parent = parent


def cable(pts, material, sx=None):
    """PVC lead with the first section held axial inside a straight plug, if present."""
    cu = bpy.data.curves.new("cable", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 3.35 * mm
    cu.bevel_resolution = 4
    cu.use_fill_caps = True
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for bp, p in zip(sp.bezier_points, pts):
        bp.co = p
        bp.handle_left_type = bp.handle_right_type = "AUTO"
        if sx and abs(p[0] - pts[0][0]) < 0.043:
            bp.handle_left_type = bp.handle_right_type = "FREE"
            bp.handle_left = Vector(p) - Vector((sx * 0.005, 0, 0))
            bp.handle_right = Vector(p) + Vector((sx * 0.005, 0, 0))
    if not sx:
        # Keep the patch lead tangent to the floor at both ends of the slack loop.
        for bp in sp.bezier_points:
            if abs(bp.co.z - cu.bevel_depth) < 1e-6:
                bp.handle_left_type = bp.handle_right_type = "FREE"
                bp.handle_left.z = bp.handle_right.z = cu.bevel_depth
    ob = bpy.data.objects.new("cable", cu)
    bpy.context.collection.objects.link(ob)
    ob.data.materials.append(material)
    return ob
