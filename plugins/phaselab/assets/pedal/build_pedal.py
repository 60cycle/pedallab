"""Run in Blender with -- art preview, -- art release or -- scene."""
from pathlib import Path
import math
import sys

import bmesh
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets/pedal"))
from pedal import (Layout, MODEL_RANGE, Nodes, assign, cylinder, label, lathe,
                   main, mat_plain, mat_rubber, mm, print_line, rounded_box)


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

    # Recess the side jacks into the cast shoulders.
    for sign in (-1, 1):
        pocket = rounded_box("recess_cutter", 22 * mm, 23 * mm, 25 * mm, 3 * mm, 2 * mm)
        pocket.location = (sign * 151 * mm, JACK_Y, 7 * mm)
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


def switch_plate(x, y, z):
    """The switch sits near the right end of the wide tread on the lower shelf."""
    z -= STEP
    cx = x - 38.5 * mm
    rim = rounded_box("grip_rim", 135 * mm, 46 * mm, 1.4 * mm, 5.5 * mm, 0.58 * mm)
    rim.location = (cx, y, z)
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
    plate = rounded_box("switch_plate", 130 * mm, 41 * mm, 1.4 * mm, 3 * mm, 0.45 * mm)
    plate.location = (cx, y, z)
    assign(plate, rubber)
    for node in rubber.node_tree.nodes:
        if node.type == "TEX_COORD":
            node.object = plate

    # Place the legend edges halfway between ribs.
    pitch = (x - cx) / 15.5
    for i in range(-25, 26):
        rib = rounded_box("grip_rib", 1.56 * mm, 38.6 * mm, 1.5 * mm, 0.4 * mm, 0.34 * mm)
        rib.location = (cx + i * pitch, y, z + 1.25 * mm)
        rib.modifiers.new("Flat rib faces", "WEIGHTED_NORMAL")
        assign(rib, rubber)
    band = rounded_box("switch_legend", 16 * pitch, 7.5 * mm, 1.8 * mm, 0.6 * mm, 0.24 * mm)
    band.location = (x, y - 15 * mm, z + 1.25 * mm)
    assign(band, rubber)
    return z + 3.05 * mm


def wordmark(x, y, z, paint):
    mark = label("PhaseLab", x, y, z, 14.5 * mm, paint)
    mark.data.shear = 0.21
    mark.data.space_character = 1.0
    mark.data.offset = 0.16 * mm
    bpy.context.view_layer.update()
    mark.scale.x = 64 * mm / mark.dimensions.x
    for side in (-1, 1):
        for row in (-1, 0, 1):
            y0 = y + row * 2 * mm
            x0 = x + row * 0.45 * mm
            print_line(x0 + side * 35 * mm, y0, x0 + side * (45 - 1.5 * abs(row)) * mm, y0, z, 0.92 * mm, paint)


def model_dial(ui, x, y):
    ui.step_knob("knob_model", "MODEL", x, y, 5, MODEL_RANGE)
    # Replace the five position dots with major and minor radial graduations.
    for dot in [o for o in bpy.context.scene.objects if o.name.startswith("dot")]:
        bpy.data.objects.remove(dot, do_unlink=True)
    minor = mat_plain("minor_ticks", (0.32, 0.31, 0.30), 0.65)
    for i in range(-20, 21):
        a = math.radians(i * MODEL_RANGE / 20)
        dx, dy = math.sin(a) * mm, math.cos(a) * mm
        major = i % 5 == 0
        r = 17.7 if major else 16.4
        print_line(x + 14 * dx, y + 14 * dy, x + r * dx, y + r * dy, ui.surface,
                   (0.55 if major else 0.35) * mm, ui.paint if major else minor)


def layout():
    side, column = 93 * mm, 27 * mm
    upper, lower = 176.5 * mm, 125.5 * mm
    top, bottom = 211.5 * mm, 98 * mm

    def controls(ui):
        stepped_deck()
        dark = mat_plain("socket", (0.009, 0.008, 0.008), 0.6)
        steel = mat_plain("gunmetal", (0.33, 0.30, 0.27), 0.36, 0.92)

        def panel(name, left, right, high=top):
            ui.panel(name, left, right, bottom, high)
            for x in (left + 4.7 * mm, right - 4.7 * mm):
                for y in (bottom + 4.7 * mm, high - 4.7 * mm):
                    # Dark seat, dished head and hex socket.
                    assign(cylinder("seat", 2.26 * mm, 0.18 * mm, (x, y, ui.surface + 0.1 * mm)), dark)
                    head = lathe("screw", [(r * mm, h * mm) for r, h in
                                         [(0, 0.16), (2, 0.16), (2, 0.3), (1.89, 0.49), (1.57, 0.54),
                                          (1.28, 0.36), (1.15, 0.43), (0.94, 0.6), (0, 0.6)]], 48)
                    head.location = (x, y, ui.surface)
                    assign(head, steel)
                    assign(cylinder("hex", 0.72 * mm, 0.08 * mm, (x, y, ui.surface + 0.61 * mm), verts=6), dark)

        panel("INPUT", -122 * mm, -64 * mm)
        ui.three_way("toggle_source", "SOURCE", -side, upper, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -side, lower, "-12", "+24", angle=-45)

        panel("PHASE", -56 * mm, 56 * mm)
        model_dial(ui, -column, upper)
        ui.two_way("toggle_mode", "MODE", column, upper)
        ui.cont_knob("knob_speed", "SPEED", -column, lower, "0", "10", angle=-27)
        ui.cont_knob("knob_depth", "DEPTH", column, lower, "0", "10", angle=135)

        panel("OUTPUT", 64 * mm, 122 * mm, 159 * mm)
        ui.cont_knob("knob_output", "LEVEL", side, lower, "-36", "+24", angle=27)
        ui.switch("phase", "PHASE ON/OFF", side, 54 * mm, mount=switch_plate)
        wordmark(-74 * mm, 54 * mm, ui.surface - STEP, ui.paint)

    return Layout(__file__, controls, top=(-134 * mm, 134 * mm, 26 * mm, 224 * mm),
                  jack_y=JACK_Y, display=(side, 189 * mm, 58 * mm, 45 * mm),
                  colour="#401f60", corner_radius=18 * mm, panel_radius=4.5 * mm,
                  print_height=1.13, label_lift=1.2 * mm,
                  camera_distance=1.475, frame_size=(1590, 1060))


if __name__ == "__main__":
    main(layout())
