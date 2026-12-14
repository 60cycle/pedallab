"""Run in Blender with -- art preview, -- art release or -- scene."""
from pathlib import Path
import sys

import bmesh
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets/pedal"))
from pedal import (Layout, MODEL_RANGE, MODEL_STEPS, Nodes, assign, label, main,
                   mat_plain, mat_rubber, mesh_obj, mm, print_line, rounded_box)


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


def wordmark(y, z, paint):
    mark = label("FuzzLab", 0, y, z, 10.5 * mm, paint)
    mark.data.shear = 0.21
    mark.data.space_character = 1.0
    mark.data.offset = 0.21 * mm
    bpy.context.view_layer.update()
    mark.scale.x = 45 * mm / mark.dimensions.x
    for side in (-1, 1):
        for row in (-1, 0, 1):
            y0 = y + row * 1.45 * mm
            x0 = row * 0.35 * mm
            print_line(x0 + side * 24 * mm, y0, x0 + side * (32 - abs(row)) * mm, y0, z, 0.72 * mm, paint)


def switch_plate(x, y, z, paint):
    nickel = mat_plain("brushed_nickel", (0.66, 0.62, 0.55), 0.33, 0.94)
    nodes = Nodes(nickel)
    grain = nodes.new("ShaderNodeVectorMath")
    grain.operation = "MULTIPLY"
    grain.inputs[1].default_value = (1, 24, 1)
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], grain.inputs[0])
    noise = nodes.new("ShaderNodeTexNoise", Scale=240.0, Detail=2.0)
    nodes.link(grain.outputs[0], noise.inputs["Vector"])
    bump = nodes.new("ShaderNodeBump", Strength=0.3, Distance=0.025 * mm)
    nodes.link(noise.outputs["Fac"], bump.inputs["Height"])
    nodes.link(bump.outputs["Normal"], nodes.bsdf.inputs["Normal"])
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
    wordmark(y + bands[0][1], surface, paint)
    return surface


def layout():
    side = 66 * mm
    top, bottom = 217 * mm, 63 * mm
    upper, middle, lower = 183 * mm, 136.5 * mm, 90 * mm

    def controls(ui):
        ui.panel("INPUT", -95 * mm, -37 * mm, bottom, top)
        ui.three_way("toggle_source", "SOURCE", -side, upper, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -side, middle, "-12", "+24", angle=-45)
        ui.cont_knob("knob_guitarvol", "GUITAR", -side, lower, "0", "10", angle=135)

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
