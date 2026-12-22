"""CompLab's single-level casting and waisted rubber tread."""
import math
from pathlib import Path
import sys

import bmesh

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets"))
from pedal import main
from pedal.controls import MODEL_RANGE
from pedal.geometry import assign, cylinder, mesh_obj, rounded_box, tread_wordmark
from pedal.layout import Layout, mm
from pedal.materials import brushed_grain, mat_plain, mat_rubber


def half_height(u):
    """Tread half-height in mm. The curve meets the flat switch land tangentially."""
    return 21.5 - 4.5 * math.cos(math.pi * min(abs(u) / 80, 1))


def tread_layer(name, y, z, inset, height, bevel, material):
    # Mirror the lower rail to close the outline. Both layers share corner centres.
    w = 122 - inset
    lower = [(-w, inset - 26)]
    lower.extend((u, inset - half_height(u)) for u in range(-80, 81, 2))
    lower.append((w, inset - 26))
    outline = lower + [(u, -v) for u, v in reversed(lower)]
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((u * mm, v * mm, 0)) for u, v in outline])
    for vert in bmesh.ops.extrude_face_region(bm, geom=[face])["geom"]:
        if isinstance(vert, bmesh.types.BMVert):
            vert.co.z = height * mm
    corners = [e for e in bm.edges if e.verts[0].co.z != e.verts[1].co.z
               and abs(e.verts[0].co.x) > 80.5 * mm]
    bmesh.ops.bevel(bm, geom=corners, offset=(6 - inset) * mm, segments=12, profile=0.5, affect="EDGES")
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    layer = mesh_obj(name, bm)
    layer.location = (0, y, z)
    edge = layer.modifiers.new("edge", "BEVEL")
    edge.width = bevel * mm
    edge.segments = 4
    edge.harden_normals = True
    assign(layer, material)
    return layer


def switch_plate(x, y, z, paint):
    nickel = mat_plain("brushed_nickel", (0.66, 0.62, 0.55), 0.33, 0.94)
    brushed_grain(nickel, (1, 24, 1), 240.0, 0.3, 0.025 * mm)
    tread_layer("grip_rim", y, z, 0, 1.4, 0.55, nickel)
    z += 1.3 * mm
    rubber = mat_rubber()
    plate = tread_layer("grip", y, z, 2, 1.4, 0.45, rubber)
    for node in rubber.node_tree.nodes:
        if node.type == "TEX_COORD":
            node.object = plate

    # Clip at the inner side of each rib on the waist, the outer side on the corners.
    pitch = x / 38.5
    for i in range(-49, 50):
        dx = i * pitch
        u = abs(dx) / mm
        reach = half_height(max(0, u - 0.8)) - 2
        if u + 0.8 > 116:
            reach = 20 + math.sqrt(4 ** 2 - (u + 0.8 - 116) ** 2)
        rib = rounded_box("grip_rib", 1.6 * mm, 2 * (reach - 1.2) * mm, 1.5 * mm,
                          0.4 * mm, 0.32 * mm)
        rib.location = (dx, y, z + 1.25 * mm)
        rib.modifiers.new("Flat rib faces", "WEIGHTED_NORMAL")
        assign(rib, rubber)

    # The logo straddles a rib and the switch straddles a groove.
    for cx, cy, width, height in [(0, y, 29 * pitch, 13 * mm),
                                  (x, y - 15 * mm, 10 * pitch, 7.5 * mm)]:
        band = rounded_box("legend", width, height, 1.8 * mm, 0.6 * mm, 0.24 * mm)
        band.location = (cx, cy, z + 1.25 * mm)
        assign(band, rubber)
    # Seat the washer and lamp bezel flush with the raised legends.
    for dy, radius in [(0, 8.8), (15, 2.5)]:
        seat = cylinder("seat", radius * mm, 1.8 * mm, (x, y + dy * mm, z + 2.15 * mm), verts=64)
        assign(seat, rubber)
    surface = z + 3.05 * mm
    tread_wordmark("CompLab", y + 1.1 * mm, surface, paint)
    return surface


def layout():
    side, column = 93 * mm, 27 * mm
    upper, lower = 176 * mm, 124 * mm
    bottom, top = 94 * mm, 211 * mm

    def controls(ui):
        ui.panel("INPUT", -122 * mm, -64 * mm, bottom, top)
        ui.three_way("toggle_source", "SOURCE", -side, upper, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -side, lower, "-12", "+24", angle=-45)

        ui.panel("COMP", -56 * mm, 56 * mm, bottom, top)
        ui.step_knob("knob_model", "MODEL", -column, upper, 4, MODEL_RANGE)
        ui.cont_knob("knob_eq", "EQ", column, upper, "LO", "HI", angle=0)
        ui.cont_knob("knob_sustain", "SUSTAIN", -column, lower, "0", "10", angle=27)
        ui.cont_knob("knob_volume", "VOLUME", column, lower, "0", "10", angle=27)

        ui.panel("OUTPUT", 64 * mm, 122 * mm, bottom, 157 * mm)
        ui.cont_knob("knob_output", "LEVEL", side, lower, "-36", "+24", angle=27)
        ui.switch("comp", "ON/OFF", side, 60 * mm,
                  mount=lambda x, y, z: switch_plate(x, y, z, ui.paint))

    return Layout(__file__, controls, top=(-132 * mm, 132 * mm, 24 * mm, 221 * mm),
                  jack_y=upper, display=(side, 188 * mm, 58 * mm, 46 * mm),
                  colour="#073031", corner_radius=14 * mm, panel_radius=4 * mm,
                  print_height=1.13, label_lift=1.2 * mm,
                  camera_distance=1.44, frame_size=(1600, 1200))


if __name__ == "__main__":
    main(layout())
