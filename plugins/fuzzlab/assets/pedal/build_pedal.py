"""Run in Blender with -- art preview, -- art release or -- scene."""
from pathlib import Path
import math
import sys

import bmesh
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets"))
from pedal import main
from pedal.controls import MODEL_RANGE, MODEL_STEPS
from pedal.geometry import assign, cylinder, label, lathe, mesh_obj, print_line, rounded_box, tread_wordmark
from pedal.layout import Layout, mm
from pedal.materials import Nodes, brushed_grain, mat_plain, mat_rubber


def grip_layer(name, x, y, z, inset, height, bevel, material):
    """One continuous sill and switch surround. Dimensions in mm relative to the switch."""
    w = 112 - inset
    bottom, shoulder, top = -46 + inset, -15 - inset, 23 - inset
    base, tip = 29 - 0.72 * inset, 17.5 - 1.35 * inset
    outline = [(-w, bottom), (w, bottom), (w, shoulder),
               (x / mm + base, shoulder), (x / mm + tip, top),
               (x / mm - tip, top), (x / mm - base, shoulder), (-w, shoulder)]
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((u * mm, v * mm, 0)) for u, v in outline])
    extruded = bmesh.ops.extrude_face_region(bm, geom=[face])
    for vert in extruded["geom"]:
        if isinstance(vert, bmesh.types.BMVert):
            vert.co.z = height * mm
    vertical = [e for e in bm.edges if e.verts[0].co.z != e.verts[1].co.z]
    bmesh.ops.bevel(bm, geom=vertical, offset=(5 - inset) * mm, segments=10, profile=0.5, affect="EDGES")
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    ob = mesh_obj(name, bm)
    ob.location = (0, y, z)
    mod = ob.modifiers.new("edge", "BEVEL")
    mod.width = bevel * mm
    mod.segments = 4
    mod.harden_normals = True
    assign(ob, material)
    return ob


def switch_plate(x, y, z, paint):
    nickel = mat_plain("brushed_nickel", (0.66, 0.62, 0.55), 0.33, 0.94)
    brushed_grain(nickel, (1, 24, 1), 240.0, 0.3, 0.025 * mm)
    grip_layer("grip_rim", x, y, z, 0, 1.2, 0.48, nickel)
    z += 1.1 * mm
    rubber = mat_rubber()
    plate = grip_layer("grip", x, y, z, 1.9, 1.4, 0.42, rubber)

    # Sample the rubber grain across the whole tread, without restarting it on each rib.
    for node in rubber.node_tree.nodes:
        if node.type == "TEX_COORD":
            node.object = plate

    # Clip the ribs only at the perimeter. The raised legends cover unbroken ribs.
    def limits(u):
        hits = []
        for edge in plate.data.edges:
            a, b = (plate.data.vertices[i].co for i in edge.vertices)
            if min(a.x, b.x) <= u < max(a.x, b.x):
                hits.append(a.y + (b.y - a.y) * (u - a.x) / (b.x - a.x))
        return min(hits), max(hits)

    # Centre the switch between ribs, with both edges of each legend in a groove.
    pitch = x / 26.5
    bands = [(0, -30.5 * mm, 27 * pitch, 10.5 * mm), (x, -15 * mm, 14 * pitch, 7.5 * mm)]
    for i in range(-43, 44):
        dx = i * pitch
        left, right = limits(dx - 0.8 * mm), limits(dx + 0.8 * mm)
        lo, hi = max(left[0], right[0]) + 0.9 * mm, min(left[1], right[1]) - 0.9 * mm
        rib = rounded_box("grip_rib", 1.6 * mm, hi - lo, 1.5 * mm, 0.35 * mm, 0.28 * mm)
        rib.location = (dx, y + (lo + hi) / 2, z + 1.25 * mm)
        rib.modifiers.new("Flat rib faces", "WEIGHTED_NORMAL")
        assign(rib, rubber)

    for cx, cy, width, height in bands:
        band = rounded_box("legend", width, height, 1.8 * mm, 0.6 * mm, 0.24 * mm)
        band.location = (cx, y + cy, z + 1.25 * mm)
        assign(band, rubber)
    surface = z + 3.05 * mm
    tread_wordmark("FuzzLab", y + bands[0][1], surface, paint)
    return surface


def cream_knob():
    """Cream Strat-style grip with the scale moulded into the rotating skirt."""
    root = bpy.data.objects.new("single_coil", None)
    bpy.context.collection.objects.link(root)
    cream = mat_plain("Ivory", (0.87, 0.73, 0.48), 0.32)

    # Radius, height and flute depth in mm. The skirt rises from the lip to the grip.
    slope = 0.6
    def skirt_height(r):
        return 1.9 + (15.2 - r) * slope

    profile = [(0, 0.2, 0), (15.2, 0.2, 0), (15.5, 0.5, 0), (15.5, 1.5, 0),
               (15.4, 1.75, 0), (15.2, skirt_height(15.2), 0), (10.4, skirt_height(10.4), 0),
               (10.35, 4.9, 0), (10.85, 5.0, 0.65), (9.85, 14.5, 0.65),
               (9.75, 14.9, 0.45), (9.35, 15.15, 0.16), (8.85, 15.25, 0), (0, 15.25, 0)]
    bm = bmesh.new()
    rings = []
    steps = 48 * 8
    for i in range(steps):
        a = math.tau * i / steps
        groove = (1 - math.cos(48 * a)) / 2
        rings.append([bm.verts.new(((r - depth * groove) * math.cos(a) * mm,
                                    (r - depth * groove) * math.sin(a) * mm, h * mm))
                      for r, h, depth in profile])
    for i, ring in enumerate(rings):
        prev = rings[i - 1]
        for j in range(len(profile) - 1):
            bm.faces.new((prev[j], ring[j], ring[j + 1], prev[j + 1])).smooth = True
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    body = mesh_obj("fluted_grip", bm)
    body.parent = root
    assign(body, cream)

    ink = mat_plain("Cap lettering", (0.027, 0.014, 0.007), 0.42)
    cap = label("VOLUME", 0, 0, 15.25 * mm, 4.0 * mm, ink)
    cap.data.space_character = 1.0
    cap.scale.x = 0.88
    cap.parent = root
    return root


def skirt_digit(root, i, a, ink, r, size, slope, lip, edge, weight=0):
    radius = r * mm
    digit = label(str(i), -radius * math.sin(a), radius * math.cos(a),
                  (lip + (edge - r) * slope) * mm, size * mm, ink, a)
    digit.data.space_character = 0.95
    digit.data.offset = weight * mm
    # Conform each stroke to the cone, including the wide two-digit marking.
    mesh = bpy.data.meshes.new_from_object(digit.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    for v in mesh.vertices:
        v.co.x *= 0.9
        v.co.z -= slope * (math.hypot(v.co.x, radius + v.co.y) - radius)
    number = bpy.data.objects.new(digit.name, mesh)
    bpy.context.collection.objects.link(number)
    number.location = digit.location
    number.rotation_euler = digit.rotation_euler
    number.parent = root
    bpy.data.objects.remove(digit, do_unlink=True)


def amber_knob():
    """Clear amber bell, with a gilt skirt and a splined insert visible through the cap."""
    root = bpy.data.objects.new("humbucker", None)
    bpy.context.collection.objects.link(root)
    amber = mat_plain("Amber acrylic", (1.0, 0.91, 0.59), 0.085)
    shader = amber.node_tree.nodes["Principled BSDF"]
    shader.inputs["Transmission Weight"].default_value = 1.0
    shader.inputs["IOR"].default_value = 1.49
    absorption = amber.node_tree.nodes.new("ShaderNodeVolumeAbsorption")
    absorption.inputs["Color"].default_value = (0.87, 0.35, 0.03, 1)
    absorption.inputs["Density"].default_value = 265
    amber.node_tree.links.new(absorption.outputs[0], amber.node_tree.nodes["Material Output"].inputs["Volume"])
    gold = mat_plain("Gold backing", (0.78, 0.48, 0.073), 0.32, 0.94)
    grain = Nodes(gold)
    # Flakes stay anchored to the skirt as it turns under the studio lights.
    fleck = grain.noise(3450, detail=1.5)
    tint = grain.mix(grain.remap(fleck, 0.22, 0.78),
                     (0.20, 0.085, 0.01, 1), (1, 0.72, 0.18, 1))
    grain.link(tint, grain.bsdf.inputs["Base Color"])
    grain.link(grain.remap(fleck, 0.3, 0.7, 0.38, 0.24), grain.bsdf.inputs["Roughness"])
    bump = grain.new("ShaderNodeBump", Strength=0.24, Distance=0.085 * mm)
    grain.link(fleck, bump.inputs["Height"])
    grain.link(bump.outputs["Normal"], grain.bsdf.inputs["Normal"])
    bronze = mat_plain("Socket", (0.09, 0.018, 0.004), 0.24, 0.74)

    def turned(name, profile, material):
        part = lathe(name, [(r * mm, h * mm) for r, h in profile], steps=192)
        for face in part.data.polygons:
            face.use_smooth = True
        assign(part, material)
        part.parent = root
        return part

    bell = turned("bell", [(0, 0.2), (15.2, 0.2), (15.5, 0.4), (15.5, 0.85),
                    (15.35, 1.1), (10.4, 5.06), (10.1, 5.4), (9.9, 6), (9.8, 7),
                    (9.8, 13.8), (9.7, 14.25), (9.45, 14.55), (9, 14.7), (8.5, 14.72),
                    (0, 14.72)], amber)
    # A softer polish over the scale keeps the white studio reflections off the numerals.
    skirt = amber.copy()
    skirt.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.14
    skirt.node_tree.nodes["Principled BSDF"].inputs["IOR"].default_value = 1.17
    bell.data.materials.append(skirt)
    for face in bell.data.polygons:
        if face.center.z < 5.1 * mm:
            face.material_index = 1
    turned("gilt_skirt", [(0, 0.35), (15.15, 0.35), (15.15, 0.69), (10.1, 4.73),
                          (9.4, 5.55), (9, 5.6), (8.2, 5.1), (7.7, 4.55), (0, 4.55)], gold)
    turned("sleeve", [(0, 4.6), (6.2, 4.6), (6.2, 5.1), (5.9, 5.4), (3.4, 5.4),
                      (3.3, 10.9), (3.1, 11.1), (0, 11.1)], bronze)
    brass = mat_plain("Brass shaft", (0.95, 0.63, 0.14), 0.37, 0.62)
    turned("shaft_end", [(0, 11.11), (3.2, 11.11), (3.18, 11.35), (3, 11.45), (0, 11.45)], brass)
    for i in range(24):
        a = i * math.tau / 24
        rib = cylinder("spline", 0.16 * mm, 5.6 * mm,
                       (3.3 * mm * math.sin(a), 3.3 * mm * math.cos(a), 8.25 * mm), verts=8)
        assign(rib, brass)
        rib.parent = root
    return root


def guitar_knob(name, x, y, z, paint, half_sweep):
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z)
    root.rotation_euler.z = -math.radians(half_sweep)
    single = cream_knob()
    humbucker = amber_knob()
    for part in (single, humbucker):
        part.parent = root
    ink = mat_plain("Volume ink", (0.027, 0.014, 0.007), 0.42)
    inlay = mat_plain("Champagne inlay", (0.52, 0.315, 0.09), 0.41, 0.17)
    for i in range(11):
        a = math.radians(half_sweep * (i / 5 - 1))
        skirt_digit(single, i, a, ink, 12.95, 4.25, 0.6, 1.9, 15.2)
        skirt_digit(humbucker, i, a, inlay, 12.24, 3.5, 0.8, 0.88, 15.35, weight=0.06)
    for i in range(21):
        a = math.radians(half_sweep * (i / 10 - 1))
        r = 14.66
        tick = rounded_box("graduation", 0.37 * mm, (1.12 if i % 2 else 1.52) * mm,
                           0.07 * mm, 0.12 * mm, 0.02 * mm)
        tick.location = (-r * mm * math.sin(a), r * mm * math.cos(a), (0.94 + (15.35 - r) * 0.8) * mm)
        tick.rotation_euler = (-math.atan(0.8), 0, a)
        assign(tick, inlay)
        tick.parent = humbucker
    print_line(x, y + 16.4 * mm, x, y + 19.2 * mm, z, 0.95 * mm, paint)
    for obj in humbucker.children:
        obj.hide_render = True
    return single, humbucker


def layout():
    side = 66 * mm
    top, bottom = 217 * mm, 63 * mm
    upper, middle, lower = 183 * mm, 136.5 * mm, 90 * mm

    def controls(ui):
        ui.panel("INPUT", -95 * mm, -37 * mm, bottom, top)
        ui.three_way("toggle_source", "SOURCE", -side, upper, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -side, middle, "-12", "+24", angle=-45)
        ui.custom_knob("knob_guitarvol", "GUITAR", -side, lower, guitar_knob, 148.5)

        ui.panel("FUZZ", -29 * mm, 29 * mm, bottom, top)
        ui.step_knob("knob_model", "MODEL", 0, upper, MODEL_STEPS, MODEL_RANGE)
        ui.cont_knob("knob_volume", "VOLUME", 0, middle, "0", "10", angle=54)
        ui.cont_knob("knob_fuzz", "FUZZ", 0, lower, "0", "10", angle=135)

        ui.panel("OUTPUT", 37 * mm, 95 * mm, 102 * mm, 163.5 * mm)
        ui.cont_knob("knob_output", "LEVEL", side, 130 * mm, "-36", "+24", angle=27)
        ui.switch("fuzz", "FUZZ ON/OFF", side, 69 * mm,
                  mount=lambda x, y, z: switch_plate(x, y, z, ui.paint))

    return Layout(__file__, controls,
                  top=(-106 * mm, 106 * mm, 27 * mm, 223 * mm),
                  jack_y=179 * mm, display=(side, 194 * mm, 58 * mm, 46 * mm),
                  colour="#6b1e1a", corner_radius=12 * mm, panel_radius=4 * mm,
                  print_height=1.18, label_lift=2.2 * mm,
                  heel_flare=11 * mm, camera_distance=1.44, frame_size=(1600, 1200))


if __name__ == "__main__":
    main(layout())
