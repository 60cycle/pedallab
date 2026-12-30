"""EchoLab's echo unit: a brushed aluminium case between walnut cheeks, its eight lamps fading
like the repeats. Local dimensions are in mm."""
import math
from pathlib import Path
import sys

import bmesh
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets"))
from pedal import art, controls as framework, main
from pedal.controls import KNOB_RANGE, knob
from pedal.geometry import assign, label, lathe, mesh_obj, print_ticks, rounded_box, tread_wordmark
from pedal.layout import DECK_H, DECK_SLOPE, FEET, Layout, mm
from pedal.materials import Nodes, brushed_grain, mat_plain
from pedal.metal_toggle import metal_toggle

TOP = (FEET + DECK_H) / mm      # the case's face, which the framework's controls stand on
CASE_X = 212                    # half the case's width, to the cheeks
CHEEK_W, CHEEK_GAP = 11, 0.7    # the gap is the dark line between wood and metal
ROLL = 10                       # the case's rolled front and back edges; every part stays on the flat
DEPTH, EDGE = 217, 2            # over the cheeks, and how far the metal stays inside them
SEAM_Y, SEAM = 55, 0.8
ROW_Y = 94
SCREW_X = CASE_X - 6.5
WINDOW_Y, WINDOW = 160.5, (394, 68)
OPENING = (378, 52)
LAMPS, LAMP_X, LAMP_PITCH = 8, -164, 33
LAMP_FADE = 0.55                # as built, each lamp's brightness against the one before it
LAMP_LEVELS = (0.015, 0.045, 0.13, 0.36, 1.0)   # the brightnesses each lamp has in the art
LAMP_HALO = (48, 37)            # half the size of a lamp's patch: its light on the pane and the frame
DISPLAY = (145, WINDOW_Y, 72, 46)
SWITCH = (110, 30)
WORDMARK_X, WORDMARK_SCALE = -110, 1.6
TIME_R = 18
PRINT_HEIGHT = 1.13
END_SIZE = 3 * mm * PRINT_HEIGHT


def box(name, x, y, z, width, depth, height, corner, bevel, material):
    part = rounded_box(name, width * mm, depth * mm, height * mm, corner * mm, bevel * mm)
    if not bevel:    # without a bevel, smooth shading would bow the flat faces
        part.data.shade_flat()
    part.location = (x * mm, y * mm, z * mm)
    assign(part, material)
    return part


def turned(name, x, y, z, profile, material, steps=96):
    part = lathe(name, [(r * mm, h * mm) for r, h in profile], steps)
    part.location = (x * mm, y * mm, z * mm)
    assign(part, material)
    return part


def aluminium():
    """Light brushed sheet, warm towards the window and cool towards the rim light."""
    metal = mat_plain("Brushed aluminium", (0.8, 0.79, 0.77), 0.4, 0.86)
    brushed_grain(metal, (1, 60, 1), 170, 0.26, 0.03 * mm)
    nodes = Nodes(metal)
    grain = nodes.new("ShaderNodeVectorMath")
    grain.operation = "MULTIPLY"
    grain.inputs[1].default_value = (2.5, 900, 2.5)
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], grain.inputs[0])
    streaks = nodes.new("ShaderNodeTexNoise", Scale=4, Detail=6)
    nodes.link(grain.outputs[0], streaks.inputs["Vector"])
    tone = nodes.mix(nodes.remap(streaks.outputs["Fac"], 0.3, 0.7),
                     (0.84, 0.825, 0.8, 1), (0.98, 0.965, 0.94, 1))
    shade = nodes.math("MULTIPLY", nodes.cavity(5 * mm), 0.6)
    nodes.link(nodes.mix(shade, tone, (0.05, 0.047, 0.045, 1)), nodes.bsdf.inputs["Base Color"])
    nodes.link(nodes.remap(nodes.noise(18), 0.3, 0.7, 0.34, 0.42), nodes.bsdf.inputs["Roughness"])
    return metal


def walnut(seed):
    """Oiled walnut: thin dark growth lines drifting along the board, over fine fibres and pores."""
    wood = mat_plain("Walnut", (0.13, 0.055, 0.025), 0.5)
    nodes = Nodes(wood)

    def node(kind, operation, a, b):
        made = nodes.new(kind)
        made.operation = operation
        for socket, value in zip(made.inputs, (a, b)):
            if isinstance(value, (int, float, tuple)):
                socket.default_value = value
            else:
                nodes.link(value, socket)
        return made.outputs[0]

    place = node("ShaderNodeVectorMath", "ADD", nodes.new("ShaderNodeTexCoord").outputs["Object"],
                 (seed * 0.31, seed * 1.7, 0))

    def noise(across, along, detail):
        """Noise with so many cells a metre across and along the grain."""
        made = nodes.new("ShaderNodeTexNoise", Scale=1, Detail=detail)
        nodes.link(node("ShaderNodeVectorMath", "MULTIPLY", place, (across, along, along)), made.inputs["Vector"])
        return made.outputs["Fac"]

    # The growth rings: evenly spaced across the board, then drawn aside by a slow drift. Each
    # darkens towards its late wood and ends in a sharp line.
    x = nodes.new("ShaderNodeSeparateXYZ")
    nodes.link(place, x.inputs[0])
    drift = node("ShaderNodeMath", "MULTIPLY", noise(45, 11, 2), 24 * mm)
    ring = node("ShaderNodeMath", "MULTIPLY", node("ShaderNodeMath", "ADD", x.outputs[0], drift), 1 / (4.2 * mm))
    late = node("ShaderNodeMath", "POWER", node("ShaderNodeMath", "FRACT", ring, 0), 5)
    late = nodes.math("MULTIPLY", late, nodes.remap(noise(160, 14, 2), 0.35, 0.6, 0.25, 0.95))

    tone = nodes.mix(nodes.remap(noise(260, 9, 3), 0.3, 0.7), (0.042, 0.0185, 0.0105, 1), (0.098, 0.044, 0.0245, 1))
    fibre = nodes.remap(noise(2600, 90, 3), 0.35, 0.65, 0, 0.6)
    pores = nodes.remap(noise(3000, 260, 2), 0.58, 0.68, 0, 0.7)
    grain = nodes.mix(fibre, tone, (0.022, 0.0095, 0.006, 1))
    grain = nodes.mix(late, grain, (0.009, 0.0045, 0.0035, 1))
    nodes.link(nodes.mix(pores, grain, (0.009, 0.0045, 0.0035, 1)), nodes.bsdf.inputs["Base Color"])
    bump = nodes.new("ShaderNodeBump", Strength=0.3, Distance=0.08 * mm)
    bump.invert = True
    nodes.link(nodes.math("MAXIMUM", pores, fibre), bump.inputs["Height"])
    nodes.link(bump.outputs[0], nodes.bsdf.inputs["Normal"])
    return wood


def smoked_glass():
    """The window's dark pane, with the studio's faint slanted reflection."""
    glass = mat_plain("Smoked glass", (0.01, 0.009, 0.008), 0.32)
    nodes = Nodes(glass)
    nodes.bsdf.inputs["Specular IOR Level"].default_value = 0.2
    slant = nodes.new("ShaderNodeVectorMath")
    slant.operation = "DOT_PRODUCT"
    slant.inputs[1].default_value = (1, -0.42, 0)
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], slant.inputs[0])
    along = slant.outputs["Value"]
    sheen = nodes.math("MULTIPLY", nodes.remap(along, -95 * mm, -88 * mm),
                       nodes.remap(along, -30 * mm, -26 * mm, 1, 0))
    nodes.link(nodes.mix(sheen, (0.009, 0.008, 0.0075, 1), (0.021, 0.02, 0.019, 1)),
               nodes.bsdf.inputs["Base Color"])
    return glass


def prism(name, outline, half_width, material):
    """A (y, z) outline extruded across the case."""
    bm = bmesh.new()
    ends = [[bm.verts.new((side * half_width * mm, y * mm, z * mm)) for y, z in outline]
            for side in (-1, 1)]
    for end in ends:
        bm.faces.new(end)
    for i in range(len(outline)):
        bm.faces.new((ends[0][i - 1], ends[0][i], ends[1][i], ends[1][i - 1]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    part = mesh_obj(name, bm)
    part.modifiers.new("Flat faces", "WEIGHTED_NORMAL").keep_sharp = True
    part.data.set_sharp_from_angle(angle=math.radians(30))
    assign(part, material)
    return part


def sheet(name, seam, edge, material):
    """One folded plate of the case: flat from the seam, rolled over at its outer edge."""
    out = math.copysign(1, edge - seam)
    outline = [(seam, FEET / mm), (seam, TOP - 0.3), (seam + out * 0.3, TOP)]
    for i in range(25):
        a = math.radians(90 * i / 24)
        outline.append((edge - out * ROLL * (1 - math.sin(a)), TOP - ROLL * (1 - math.cos(a))))
    prism(name, outline + [(edge, FEET / mm)], CASE_X - CHEEK_GAP, material)


def cheek(side, wood):
    """A walnut board in the case's own side profile, a little proud of it, its long edges just broken."""
    proud = 1
    radius = ROLL + EDGE
    rear = [(DEPTH - radius * (1 - math.sin(a)), TOP + proud - radius * (1 - math.cos(a)))
            for a in (math.pi / 2 * i / 24 for i in range(25))] + [(DEPTH, 2)]
    outline = rear + [(DEPTH - y, z) for y, z in reversed(rear)]
    board = prism("cheek", outline, CHEEK_W / 2, wood)
    board.location.x = side * (CASE_X + CHEEK_W / 2) * mm
    board.modifiers.clear()
    edge = board.modifiers.new("Broken edge", "BEVEL")
    edge.width, edge.segments, edge.harden_normals = 0.8 * mm, 4, True
    edge.angle_limit = math.radians(50)


def case(metal):
    """The framework's casting becomes the dark chassis that shows through the seam."""
    deck = bpy.data.objects["deck"]
    chassis = prism("chassis", [(4, FEET / mm), (4, TOP - ROLL), (ROLL, TOP - 1.2), (DEPTH - ROLL, TOP - 1.2),
                                (DEPTH - 4, TOP - ROLL), (DEPTH - 4, FEET / mm)], CASE_X - 2,
                    bpy.data.materials["feet"])
    deck.modifiers.clear()
    deck.location = (0, 0, 0)
    deck.data = chassis.data
    bpy.data.objects.remove(chassis)
    bpy.data.objects["bottom_plate"].dimensions.x = 2 * (CASE_X - 8) * mm

    sheet("foot_plate", SEAM_Y - SEAM / 2, EDGE, metal)
    sheet("control_plate", SEAM_Y + SEAM / 2, DEPTH - EDGE, metal)
    for side in (-1, 1):
        cheek(side, walnut(side))


def machine_screw(x, y, z, r, turn, steel, dark, cross=False):
    turned("machine_screw", x, y, z, [(0, -0.5), (r + 0.25, -0.5), (r + 0.25, 0.04), (0, 0.04)], dark, 48)
    turned("machine_screw", x, y, z, [(0, 0), (r, 0), (r, 0.3), (r - 0.35, 0.55), (0, 0.65)], steel, 48)
    for angle in (turn, turn + 90) if cross else (turn,):
        slot = box("drive", x, y, z + 0.6, r * (1.2 if cross else 1.9), 0.75, 0.1, 0.1, 0, dark)
        slot.rotation_euler.z = math.radians(angle)


def set_lamp(i, level):
    """Light echo lamp i, 0 to 1, and its glow on the pane."""
    dome = bpy.data.objects[f"lamp_echo_{i}"]
    dome.active_material.node_tree.nodes["Level"].outputs[0].default_value = level
    bpy.data.objects[f"glow_echo_{i}"].data.energy = 0.16 * level


def lamp(i, steel, dark):
    x, z = LAMP_X + i * LAMP_PITCH, TOP + 0.4
    turned("lamp_bezel", x, WINDOW_Y, z, [(7.1, 0), (9, 0), (9, 1.6), (8.7, 2.3), (8.2, 2.6), (7.7, 2.4),
                                          (7.2, 1.7), (7.1, 0)], steel)
    turned("lamp_seat", x, WINDOW_Y, z, [(0, 0), (7.4, 0), (7.4, 0.9), (0, 0.9)], dark)
    dome = turned(f"lamp_echo_{i}", x, WINDOW_Y, z + 0.9,
                  [(0, 0)] + [(7.1 * math.cos(a), 4.6 * math.sin(a))
                              for a in (math.pi / 2 * k / 16 for k in range(17))], dark)

    lens = mat_plain(f"Amber lens {i}", (0.02, 0.0065, 0.002), 0.07)
    nodes = Nodes(lens)
    level = nodes.new("ShaderNodeValue")
    level.name = "Level"
    # The bulb behind the lens: a hot centre in an amber body, dark at the rim.
    flat = nodes.new("ShaderNodeVectorMath")
    flat.operation = "MULTIPLY"
    flat.inputs[1].default_value = (1, 1, 0)
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], flat.inputs[0])
    radius = nodes.new("ShaderNodeVectorMath")
    radius.operation = "LENGTH"
    nodes.link(flat.outputs[0], radius.inputs[0])
    body = nodes.remap(radius.outputs["Value"], 0, 7.1 * mm, 1, 0)
    core = nodes.math("POWER", body, 2.2)
    nodes.link(nodes.mix(core, (1, 0.33, 0.012, 1), (1, 0.7, 0.1, 1)), nodes.bsdf.inputs["Emission Color"])
    power = nodes.new("ShaderNodeMath")
    power.operation = "MULTIPLY"
    nodes.link(level.outputs[0], power.inputs[0])
    nodes.link(nodes.remap(core, 0, 1, 0.3, 7), power.inputs[1])
    nodes.link(power.outputs[0], nodes.bsdf.inputs["Emission Strength"])
    assign(dome, lens)

    light = bpy.data.lights.new(f"glow_echo_{i}", "POINT")
    light.color = (1, 0.45, 0.12)
    light.shadow_soft_size = 6 * mm
    glow = bpy.data.objects.new(light.name, light)
    bpy.context.collection.objects.link(glow)
    glow.location = (x * mm, WINDOW_Y * mm, (z + 14) * mm)
    glow.visible_glossy = False
    set_lamp(i, LAMP_FADE ** i)


def window(metal, steel, dark):
    width, height = OPENING
    box("pane", 0, WINDOW_Y, TOP - 0.6, width + 2, height + 2, 1, 4, 0, smoked_glass())
    frame = box("window_frame", 0, WINDOW_Y, TOP, *WINDOW, 3.4, 5, 0.9, metal)
    opening = box("recess_cutter_window", 0, WINDOW_Y, TOP - 5, width, height, 20, 3.5, 0, dark)
    opening.hide_render = True
    opening.display_type = "WIRE"
    cut = frame.modifiers.new("Opening", "BOOLEAN")
    cut.operation = "DIFFERENCE"
    cut.object = opening
    lip = frame.modifiers.new("Lip", "BEVEL")
    lip.width, lip.segments = 0.5 * mm, 3
    for sx in (-1, 1):
        for sy in (-1, 1):
            machine_screw(sx * (WINDOW[0] / 2 - 4.2), WINDOW_Y + sy * (WINDOW[1] / 2 - 4.2), TOP + 3.4,
                          2.1, 20 + 37 * sx + 11 * sy, steel, dark, cross=True)
    for i in range(LAMPS):
        lamp(i, steel, dark)


def lamp_layer(i):
    """Lamp i lit by itself, at each of LAMP_LEVELS, for the editor to light with the echoes."""
    x, y = LAMP_X + i * LAMP_PITCH, WINDOW_Y
    w, h = LAMP_HALO

    def pose(frame):
        for j in range(LAMPS):
            set_lamp(j, LAMP_LEVELS[frame] if j == i else 0)

    rect = art.pixel_rect([((x + sx * w) * mm, (y + sy * h) * mm, TOP * mm) for sx in (-1, 1) for sy in (-1, 1)],
                          art.feather_px())
    return f"lamp_echo_{i}", rect, len(LAMP_LEVELS), pose, {"levels": LAMP_LEVELS}


def art_layers(layout, controls, pivot, px_per_mm, sweep_frames, layers=art.animated_layers):
    """The framework's layers and the lamps', which are dark in the background."""
    animated, controls_rest = layers(layout, controls, pivot, px_per_mm, sweep_frames)

    def rest():
        controls_rest()
        for i in range(LAMPS):
            set_lamp(i, 0)

    return animated + [lamp_layer(i) for i in range(LAMPS)], rest


def preview(layers, renders, render=art.render_preview):
    """The framework poses all layers at once; the lamps' patches overlap, so they take turns."""
    render([layer for layer in layers if "levels" not in layer[4]], renders)
    for layer in layers:
        if "levels" in layer[4]:
            render([layer], renders)


def time_knob(name, x, y, z, paint, half_sweep):
    """The framework's knob, half as large again, with a finer scale."""
    materials = bpy.data.materials
    knob(name, x, y, z, TIME_R * mm, 14, {"bakelite": materials["Bakelite"], "paint": paint,
                                          "turned_aluminium": materials["Turned aluminium"]})
    print_ticks(x, y, z, 23 * mm, 21, -half_sweep, half_sweep, paint)
    for text, side in (("0", -1), ("10", 1)):
        label(text, x + side * 19 * mm, y - 21 * mm, z, END_SIZE, paint)
    return ()


def layout():
    def controls(ui):
        metal = aluminium()
        steel = mat_plain("Screw steel", (0.74, 0.72, 0.68), 0.36, 0.9)
        dark = bpy.data.materials["feet"]
        case(metal)

        y = ROW_Y * mm
        ui.three_way("toggle_source", "SOURCE", -180 * mm, y, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -140 * mm, y, "-12", "+24", angle=-45)
        ui.step_knob("knob_model", "MODEL", -101 * mm, y, 3, 45)
        # Not straight up at rest: the editor samples the spot above a knob for its N/A tape.
        ui.cont_knob("knob_gain", "GAIN", -62 * mm, y, "0", "10", angle=-40)
        ui.custom_knob("knob_time", "TIME", -15 * mm, y, time_knob, KNOB_RANGE)
        ui.cont_knob("knob_repeats", "REPEATS", 32 * mm, y, "0", "10", angle=-32)
        ui.cont_knob("knob_mix", "MIX", 71 * mm, y, "0", "10", angle=27)
        ui.cont_knob("knob_depth", "DEPTH", 110 * mm, y, "0", "10", angle=-54)
        ui.two_way("toggle_mode", "MODE", 152 * mm, y)
        ui.cont_knob("knob_output", "LEVEL", 180 * mm, y, "-36", "+24", angle=27)
        for name in ("source", "mode"):    # named under the bat, as CHORUS and VIBRATO are
            bpy.data.objects["label_" + name.upper()].location.x = bpy.data.objects["toggle_" + name].location.x
        for text, dy in (("CHORUS", 14.5), ("VIBRATO", -14)):
            label(text, bpy.data.objects["toggle_mode"].location.x, y + dy * mm, TOP * mm, END_SIZE, ui.paint)
        ui.switch("echo", "ON/OFF", *(v * mm for v in SWITCH))

        before = set(bpy.data.objects)
        tread_wordmark("EchoLab", 0, TOP * mm, ui.paint)
        bpy.data.objects["label_EchoLab"].scale.x *= 0.95
        for part in set(bpy.data.objects) - before:
            part.location.x = WORDMARK_X * mm + part.location.x * WORDMARK_SCALE
            part.location.y = SWITCH[1] * mm + part.location.y * WORDMARK_SCALE
            part.scale.xy = [s * WORDMARK_SCALE for s in part.scale.xy]

        # The print is dark on the bare metal; the knobs keep the light paint for their pointers.
        ink = mat_plain("Charcoal ink", (0.016, 0.016, 0.018), 0.6)
        for part in bpy.data.objects:
            if part.type in ("MESH", "FONT") and part.data.materials and part.data.materials[0] == ui.paint:
                assign(part, ink)

        window(metal, steel, dark)
        for i, (x, sy) in enumerate(((-SCREW_X, 199), (0, 199.5), (SCREW_X, 199), (-SCREW_X, 63), (SCREW_X, 63),
                                     (-SCREW_X, 47), (SCREW_X, 47), (-SCREW_X, 18), (SCREW_X, 18))):
            machine_screw(x, sy, TOP, 2.7, i * 53, steel, dark)

    # The plugs seat on the cheeks: the framework puts them 7 mm inside the casting's foot.
    side = CASE_X + CHEEK_W + 8 - DECK_SLOPE / mm
    framework.toggle = metal_toggle
    art.animated_layers, art.render_preview = art_layers, preview
    return Layout(__file__, controls, top=(-side * mm, side * mm, DECK_SLOPE, DEPTH * mm - DECK_SLOPE),
                  jack_y=108 * mm, display=tuple(v * mm for v in DISPLAY), print_height=PRINT_HEIGHT,
                  camera_distance=1.74, frame_size=(1920, 1080))


if __name__ == "__main__":
    main(layout())
