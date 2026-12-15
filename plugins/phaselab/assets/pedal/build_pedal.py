"""Run in Blender with -- art preview, -- art release or -- scene."""
from pathlib import Path
import math
import sys

import bmesh
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets/pedal"))
from pedal import (Layout, MODEL_RANGE, Nodes, assign,
                   main, mat_plain, mat_rubber, mm, rounded_box, tread_wordmark)


STEP = 9 * mm
JACK_Y = 175 * mm


def stepped_deck():
    """Lower the footswitch end of the casting, keeping the side walls continuous."""
    deck = bpy.data.objects["deck"]
    bm = bmesh.new()
    bm.from_mesh(deck.data)
    for y in (90, 83):
        bmesh.ops.bisect_plane(bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
                               plane_co=(0, y * mm - deck.location.y, 0), plane_no=(0, 1, 0))
    for v in bm.verts:
        if v.co.z > 0 and v.co.y + deck.location.y < 86 * mm:
            v.co.z -= STEP
            v.co.x += math.copysign(4 * mm, v.co.x)
    bm.to_mesh(deck.data)
    bm.free()


def switch_plate(x, y, z, paint):
    """The switch sits near the right end of the wide tread on the lower shelf."""
    z -= STEP
    rim = rounded_box("grip_rim", 260 * mm, 46 * mm, 1.4 * mm, 5.5 * mm, 0.58 * mm)
    rim.location = (0, y, z)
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
    assign(rim, nickel)
    z += 1.3 * mm
    rubber = mat_rubber()
    plate = rounded_box("switch_plate", 255 * mm, 41 * mm, 1.4 * mm, 3 * mm, 0.45 * mm)
    plate.location = (0, y, z)
    assign(plate, rubber)
    for node in rubber.node_tree.nodes:
        if node.type == "TEX_COORD":
            node.object = plate

    # Place the legend edges halfway between ribs.
    pitch = x / 37.5
    for i in range(-50, 51):
        rib = rounded_box("grip_rib", 1.56 * mm, 38.6 * mm, 1.5 * mm, 0.4 * mm, 0.34 * mm)
        rib.location = (i * pitch, y, z + 1.25 * mm)
        rib.modifiers.new("Flat rib faces", "WEIGHTED_NORMAL")
        assign(rib, rubber)
    band = rounded_box("switch_legend", 16 * pitch, 7.5 * mm, 1.8 * mm, 0.6 * mm, 0.24 * mm)
    band.location = (x, y - 15 * mm, z + 1.25 * mm)
    assign(band, rubber)
    badge = rounded_box("logo_badge", 27 * pitch, 10.5 * mm, 1.8 * mm, 0.6 * mm, 0.24 * mm)
    badge.location = (0, y, z + 1.25 * mm)
    assign(badge, rubber)
    surface = z + 3.05 * mm
    tread_wordmark("PhaseLab", y, surface, paint)
    return surface


def layout():
    side, column = 93 * mm, 27 * mm
    upper, lower = 176.5 * mm, 125.5 * mm
    top, bottom = 211.5 * mm, 98 * mm

    def controls(ui):
        stepped_deck()
        ui.panel("INPUT", -122 * mm, -64 * mm, bottom, top)
        ui.three_way("toggle_source", "SOURCE", -side, upper, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -side, lower, "-12", "+24", angle=-45)

        ui.panel("PHASE", -56 * mm, 56 * mm, bottom, top)
        ui.step_knob("knob_model", "MODEL", -column, upper, 5, MODEL_RANGE, dots=False)
        ui.two_way("toggle_mode", "MODE", column, upper)
        ui.cont_knob("knob_speed", "SPEED", -column, lower, "0", "10", angle=-27)
        ui.cont_knob("knob_depth", "DEPTH", column, lower, "0", "10", angle=135)

        ui.panel("OUTPUT", 64 * mm, 122 * mm, bottom, 159 * mm)
        ui.cont_knob("knob_output", "LEVEL", side, lower, "-36", "+24", angle=27)
        ui.switch("phase", "PHASE ON/OFF", side, 54 * mm,
                  mount=lambda x, y, z: switch_plate(x, y, z, ui.paint))

    return Layout(__file__, controls, top=(-134 * mm, 134 * mm, 26 * mm, 224 * mm),
                  jack_y=JACK_Y, display=(side, 189 * mm, 58 * mm, 45 * mm),
                  colour="#401f60", corner_radius=18 * mm, panel_radius=4.5 * mm,
                  print_height=1.13, label_lift=1.2 * mm,
                  camera_distance=1.475, frame_size=(1590, 1060))


if __name__ == "__main__":
    main(layout())
