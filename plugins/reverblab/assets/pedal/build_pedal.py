"""ReverbLab's twin-valve spring unit. Local fabrication dimensions are in mm."""
import math
from pathlib import Path
import sys

import bmesh
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets"))
from pedal import main
from pedal.controls import MODEL_RANGE
from pedal.geometry import assign, cylinder, label, lathe, rounded_box, tread_wordmark
from pedal.layout import DECK_H, FEET, Layout, mm
from pedal.materials import Nodes, brushed_grain, mat_plain
from pedal.model import screw


# The rear deck shares the display datum. The front hardware uses the
# original panel drawing, enlarged as a unit to fill the wider shoulders.
UPPER = (FEET + DECK_H) / mm
DECK = UPPER + 15
FRONT_SCALE = 1.4
TANK_WIDTH = 362
TANK_EDGE = TANK_WIDTH * FRONT_SCALE / 2
CAGE_WIDTH, DISPLAY_WIDTH = 340, 126
DISPLAY = (TANK_EDGE - DISPLAY_WIDTH / 2, 356, DISPLAY_WIDTH, 100)
SWITCH_X = 126
CENTRE = 0
ROW_WIDTH, ROW_RADIUS = 404, 6
GAP = 6
PANEL_Y, PANEL_H = 97, 70
TREAD_Y = PANEL_Y - PANEL_H / 2 - GAP - 25
TANK_Y = PANEL_Y + PANEL_H / 2 + GAP + 31
PREVIEW = sys.argv[-2:] == ["art", "preview"]


def box(name, x, y, z, width, height, depth, corner, bevel, material):
    part = rounded_box(name, width * mm, height * mm, depth * mm, corner * mm, bevel * mm)
    part.location = (x * mm, y * mm, z * mm)
    assign(part, material)
    return part


def rod(name, x, y, z, radius, length, material, axis="X"):
    rotation = {"X": (0, math.pi / 2, 0), "Z": (0, 0, 0)}
    part = cylinder(name, radius * mm, length * mm, (x * mm, y * mm, z * mm), rotation[axis])
    edge = part.modifiers.new("Rolled edge", "BEVEL")
    edge.width = min(0.35, length / 4, radius / 3) * mm
    edge.segments = 3
    assign(part, material)


def wire(name, points, radius, material):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = radius * mm
    curve.bevel_resolution = 4 if name == "guard" else 1
    curve.use_fill_caps = True
    path = curve.splines.new("POLY")
    path.use_smooth = True
    path.points.add(len(points) - 1)
    for p, (x, y, z) in zip(path.points, points):
        p.co = (x * mm, y * mm, z * mm, 1)
    part = bpy.data.objects.new(name, curve)
    bpy.context.collection.objects.link(part)
    assign(part, material)


def coil(x, y, z, length, radius, turns, gauge, material):
    steps = 10 if PREVIEW else 20
    count = turns * steps
    points = []
    for i in range(count + 1):
        a = math.tau * i / steps
        points.append((x + length * (i / count - 0.5), y + radius * math.sin(a),
                       z + radius * math.cos(a)))
    wire("coil", points, gauge, material)


def handle(x, y, z, span, radius, metal, vertical=False):
    """Bent guard rail with a ferrule at each end."""
    def position(u, h):
        return (x, y + u, h) if vertical else (x + u, y, h)

    points = []
    for side in (-1, 1):
        rod("ferrule", *position(side * span, z + 1), radius + 1.3, 2.2, metal, "Z")
        bend = 5 if vertical else 10
        end = [position(side * span, z)]
        for i in range(13):
            a = math.pi * i / 24
            end.append(position(side * (span - bend + bend * math.cos(a)),
                                z + (9 if vertical else 57) + bend * math.sin(a)))
        points.extend(end if side < 0 else reversed(end))
    wire("guard", points, radius, metal)


def glow(x, y, z, power, size, colour):
    lamp = bpy.data.lights.new("pilot", "POINT")
    lamp.energy = power
    lamp.shadow_soft_size = size * mm
    lamp.color = colour
    obj = bpy.data.objects.new("pilot", lamp)
    bpy.context.collection.objects.link(obj)
    obj.location = (x * mm, y * mm, z * mm)
    # Keep the light on the hardware without imaging the bulb through glass.
    obj.visible_transmission = False


def cabinet():
    """Sweep a single closed skin from the toe, over the roll, to the rear."""
    deck = bpy.data.objects["deck"]
    bm = bmesh.new()
    sections = []
    for y, half_width, height in ((0, 301, DECK), (286, 301, DECK),
                                  (295, 293, UPPER), (418, 293, UPPER)):
        sections.append([bm.verts.new((x * mm, y * mm, z))
                         for x, z in ((-half_width, FEET), (half_width, FEET),
                                      (half_width, height * mm), (-half_width, height * mm))])
    for a, b in zip(sections, sections[1:]):
        for i in range(4):
            bm.faces.new((a[i-1], a[i], b[i], b[i-1]))
    corners = []
    for end in (sections[0], sections[-1]):
        bm.faces.new(end)
        corners.extend(bm.edges.get((end[i], end[3-i])) for i in (0, 1))
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bmesh.ops.bevel(bm, geom=corners, offset=9 * mm, segments=8, profile=0.5, affect="EDGES")
    bm.to_mesh(deck.data)
    bm.free()
    deck.location = (0, 0, 0)
    deck.modifiers["edges"].width = 3.6 * mm
    bpy.data.objects["bottom_plate"].scale.x = 583 / 599


def tolex():
    """Emboss the shared finish with irregular grain and fine pores."""
    nodes = Nodes(bpy.data.objects["deck"].active_material)
    finish = nodes.bsdf.inputs
    finish["Specular IOR Level"].default_value = 0.22
    nodes.link(nodes.remap(nodes.noise(380), 0, 1, 0.43, 0.58), finish["Roughness"])
    # Balance the amber key and blue rim across the upholstery alone.
    coords = nodes.new("ShaderNodeSeparateXYZ")
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Generated"], coords.inputs[0])
    # The exposed toe roll is burnished, catching the studio reflection
    # even where the tread casts a shadow across the tolex.
    roll = nodes.remap(coords.outputs["Y"], 0, 0.015, 1, 0)
    nodes.link(nodes.math("MULTIPLY", roll, 0.48), finish["Coat Weight"])
    finish["Coat Roughness"].default_value = 0.32
    nodes.link(nodes.remap(roll, 0, 1, 0, 0.13), finish["Sheen Weight"])
    finish["Sheen Tint"].default_value = (1, 0.65, 0.42, 1)
    tint = nodes.mix(nodes.remap(coords.outputs["X"], 0.1, 0.88),
                     (1, 1.48, 2.38, 1), (0.84, 0.83, 0.82, 1))
    dye = nodes.new("ShaderNodeVectorMath")
    dye.operation = "MULTIPLY"
    nodes.link(finish["Base Color"].links[0].from_socket, dye.inputs[0])
    nodes.link(tint, dye.inputs[1])
    shade = nodes.math("MULTIPLY", nodes.cavity(16 * mm), 0.54)
    nodes.link(nodes.mix(shade, dye.outputs[0], (0.003, 0.002, 0.001, 1)), finish["Base Color"])
    finish["Normal"].links[0].from_node.inputs["Strength"].default_value = 0.28
    cells = nodes.new("ShaderNodeTexVoronoi", Scale=410)
    cells.feature = "DISTANCE_TO_EDGE"
    warp = nodes.new("ShaderNodeVectorMath")
    warp.operation = "ADD"
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], warp.inputs[0])
    nodes.link(nodes.math("MULTIPLY", nodes.noise(430, 2), 0.002), warp.inputs[1])
    nodes.link(warp.outputs[0], cells.inputs["Vector"])
    grain = nodes.remap(cells.outputs["Distance"], 0, 0.14)
    bump = nodes.new("ShaderNodeBump", Strength=0.34, Distance=0.26 * mm)
    nodes.link(grain, bump.inputs["Height"])
    nodes.link(nodes.bsdf.inputs["Normal"].links[0].from_socket, bump.inputs["Normal"])
    nodes.link(bump.outputs[0], nodes.bsdf.inputs["Normal"])


def satin(name, left, right, roughness, metallic, reach):
    """Grade the wide satin surfaces under the studio's warm key and cool rim."""
    mat = mat_plain(name, left, roughness, metallic)
    nodes = Nodes(mat)
    xyz = nodes.new("ShaderNodeSeparateXYZ")
    nodes.link(nodes.new("ShaderNodeNewGeometry").outputs["Position"], xyz.inputs[0])
    across = nodes.remap(xyz.outputs["X"], -265 * mm, 265 * mm)
    colour = nodes.mix(across, (*left, 1), (*right, 1))
    shade = nodes.math("MULTIPLY", nodes.cavity(reach * mm), 0.72)
    nodes.link(nodes.mix(shade, colour, (0.002, 0.002, 0.002, 1)), nodes.bsdf.inputs["Base Color"])
    return mat


def materials():
    nickel = mat_plain("brushed_nickel", (0.66, 0.62, 0.55), 0.33, 0.94)
    brushed_grain(nickel, (1, 24, 1), 240, 0.3, 0.025 * mm)
    glass = mat_plain("Clear glass", (0.96, 0.98, 1), 0.08)
    nodes = Nodes(glass)
    nodes.bsdf.inputs["Transmission Weight"].default_value = 1
    nodes.bsdf.inputs["IOR"].default_value = 1.48
    nodes.bsdf.inputs["Roughness"].default_value = 0.022
    # Pass direct light through the pane without relying on refractive caustics.
    mix = nodes.new("ShaderNodeMixShader")
    nodes.link(nodes.new("ShaderNodeLightPath").outputs["Is Shadow Ray"], mix.inputs[0])
    nodes.link(nodes.bsdf.outputs[0], mix.inputs[1])
    nodes.link(nodes.new("ShaderNodeBsdfTransparent").outputs[0], mix.inputs[2])
    nodes.link(mix.outputs[0], nodes.nt.nodes["Material Output"].inputs["Surface"])
    aluminium = satin("Brushed aluminium", (0.35, 0.33, 0.30), (0.24, 0.23, 0.21), 0.39, 0.82, 16)
    brushed_grain(aluminium, (1, 28, 1), 200, 0.34, 0.03 * mm)
    frame = satin("Satin steel", (0.50, 0.48, 0.45), (0.26, 0.25, 0.23), 0.42, 0.92, 7)
    tray = satin("Pan", (0.18, 0.17, 0.16), (0.10, 0.094, 0.09), 0.47, 0.86, 12)
    for metal in (frame, tray):
        brushed_grain(metal, (1, 24, 1), 240, 0.3, 0.025 * mm)
    heater = mat_plain("Heater", (1, 0.24, 0.02), 0.4)
    shader = heater.node_tree.nodes["Principled BSDF"]
    thermal = Nodes(heater)
    filament = thermal.new("ShaderNodeBlackbody", Temperature=1900)
    thermal.link(filament.outputs[0], shader.inputs["Emission Color"])
    shader.inputs["Emission Strength"].default_value = 7
    cathode = mat_plain("Hot cathode", (0.055, 0.035, 0.02), 0.45)
    hot = cathode.node_tree.nodes["Principled BSDF"]
    hot.inputs["Emission Color"].default_value = (1, 0.16, 0.012, 1)
    hot.inputs["Emission Strength"].default_value = 0.30
    return dict(frame=frame, tray=tray, copper=mat_plain("Enamel copper", (0.53, 0.15, 0.04), 0.29, 0.8),
                red=mat_plain("Insulation", (0.24, 0.022, 0.01), 0.45),
                cathode=cathode, aluminium=aluminium, nickel=nickel,
                mica=mat_plain("Mica", (0.51, 0.45, 0.34), 0.46, 0.3),
                spring=mat_plain("Spring steel", (0.58, 0.56, 0.51), 0.19, 0.97),
                getter=mat_plain("Getter", (0.62, 0.61, 0.58), 0.085, 1), glass=glass, heater=heater,
                steel=mat_plain("Polished steel", (0.68, 0.65, 0.61), 0.2, 0.96),
                brass=mat_plain("Brass", (0.76, 0.41, 0.12), 0.28, 0.9),
                dark=mat_plain("Enamel", (0.009, 0.008, 0.007), 0.34),
                plate=mat_plain("Anode", (0.085, 0.08, 0.078), 0.28, 0.8),
                feet=bpy.data.materials["feet"], ceramic=mat_plain("Porcelain", (0.9, 0.86, 0.76), 0.23))


def surround(name, y, height, m):
    """Rolled nickel edge seated on a shadow line around the inset face."""
    box(name + "_seal", CENTRE, y, DECK, ROW_WIDTH, height, 0.85, ROW_RADIUS, 0.32, m["dark"])
    box(name + "_rim", CENTRE, y, DECK + 0.7, ROW_WIDTH, height, 1.5,
        ROW_RADIUS, 0.55, m["nickel"])


def tread(m, paint):
    y = TREAD_Y
    surround("grip", y, 50, m)
    rubber = bpy.data.materials["rubber"]
    # Retain the shared dust in the grooves, shade the rubber under the switches.
    nodes = Nodes(rubber)
    colour = nodes.bsdf.inputs["Base Color"]
    shade = nodes.math("MULTIPLY", nodes.cavity(12 * mm), 0.48)
    nodes.link(nodes.mix(shade, colour.links[0].from_socket, (0.002, 0.002, 0.002, 1)), colour)
    plate = box("grip", CENTRE, y, DECK + 2.1, ROW_WIDTH - 4, 46, 1.5, ROW_RADIUS - 2, 0.5, rubber)
    for node in rubber.node_tree.nodes:
        if node.type == "TEX_COORD":
            node.object = plate
    z = DECK + 3.5
    for i in range(-66, 67):
        rib = box("grip_rib", i * 3, y, z, 1.65, 42, 1.5, 0.45, 0.35, rubber)
        rib.modifiers.new("Flat rib faces", "WEIGHTED_NORMAL")
    for x in (-SWITCH_X, SWITCH_X):
        box("legend", x, y - 15, z, 27, 8, 1.8, 1, 0.25, rubber)
        for dy, radius in [(0, 9), (12.5, 2.7)]:
            rod("seat", x, y + dy, z + 0.9, radius, 1.8, rubber, "Z")
    box("badge", 0, y, z, 78, 16, 2, 2, 0.5, rubber)
    tread_wordmark("ReverbLab", y * mm, (z + 2) * mm, paint)
    return (z + 1.8) * mm


def countersunk(x, y, z, m):
    """Countersink with a polished chamfer and recessed Phillips head."""
    profile = [(0, -0.3), (3.3, -0.3), (3.3, 0.1), (3.1, 0.24),
               (2.65, 0.02), (2.5, 0.04), (2.25, 0.18), (1.5, 0.24), (0, 0.26)]
    head = lathe("flush_screw", [(r * mm, h * mm) for r, h in profile], steps=40)
    head.location = (x * mm, y * mm, z * mm)
    assign(head, m["steel"])
    for angle in (0, math.pi / 2):
        slot = box("drive", x, y, z + 0.23, 3.2, 0.78, 0.05, 0.16, 0, m["dark"])
        slot.rotation_euler.z = x * 0.03 + y + angle


def transducer(side, y, z, m):
    """One E stack. Its centre tongue carries a common winding for both gaps."""
    def x(d):
        return side * d

    base = DECK + 2.6
    box("mounting_foot", x(148), y, base, 24, 32, 1, 1.6, 0.3, m["nickel"])
    for row in (-1, 1):
        countersunk(x(156), y + row * 11, base + 1, m)
    box("bearing_bracket", x(153), y, base + 1, 2, 20, 7, 0.55, 0.25, m["steel"])
    for i in range(6):
        h = base + 1 + i * 1.12
        box("yoke", x(150), y, h, 3, 29, 1.08, 0.3, 0.12, m["plate"])
        for row in (-1, 0, 1):
            box("pole", x(142), y + row * 12.5, h, 13, 4, 1.08, 0.4, 0.12, m["plate"])
    for d in (136, 147.5):
        box("bobbin", x(d), y, z - 4.3, 1.6, 10, 8.6, 0.45, 0.3, m["dark"])
    rod("winding", x(141.75), y, z, 4, 10, m["copper"])
    for i in range(20):
        rod("copper_turn", x(137 + 0.5 * i), y, z, 4.15, 0.44, m["copper"])
    for row in (-1, 1):
        cy = y + row * 8
        rod("support_tube", x(150), cy, z, 1.75, 8, m["brass"])
        rod("torsion_wire", x(140), cy, z, 0.45, 14, m["steel"])
        rod("magnet", x(141.5), cy, z, 2.3, 5.8, m["getter"])
        # Brass loop in the tray plane. Hook the last turn through it vertically.
        wire("eyelet", [(x(130 + 4 * math.cos(a)), cy + 3.7 * math.sin(a), z)
                        for a in (math.tau * i / 32 for i in range(33))], 0.66, m["brass"])
        hook = [(x(125), cy, z + 4.35), (x(126), cy, z + 2.2)]
        hook += [(x(126 + 2.2 * math.sin(a)), cy + 0.6 * math.sin(a), z + 2.2 * math.cos(a))
                 for a in (math.pi * i / 16 for i in range(22))]
        wire("spring_hook", hook, 0.41, m["spring"])
        # Strain relief at the wall and a twisted pair running over the bracket.
        lead = [(x(146), y + row * 3, z + 2), (x(148), y + row * 3, z + 4.6)]
        for i in range(81):
            t = i / 80
            a = math.tau * 4 * t
            lead.append((x(149 + t * 20), y + row * 0.7 * math.cos(a),
                         z + 4.6 - 4.6 * t + row * 0.7 * math.sin(a)))
        wire("pickup_lead", lead, 0.44, m["dark" if row < 0 else "red"])
    rod("grommet", x(170), y, z, 2.8, 4, m["dark"])


def spring_tank(m):
    y = TANK_Y
    rim = box("tank_frame", CENTRE, y + 1, DECK, TANK_WIDTH, 64, 15, 6, 1, m["frame"])
    opening = box("recess_cutter_tank", 0, y, DECK + 2, 344, 40, 16, 4, 0.8, m["plate"])
    opening.hide_render = True
    opening.display_type = "WIRE"
    cut = rim.modifiers.new("Tank well", "BOOLEAN")
    cut.operation = "DIFFERENCE"
    cut.object = opening
    edge = rim.modifiers.new("Window lip", "BEVEL")
    edge.width, edge.segments = 0.6 * mm, 3
    box("tray", 0, y, DECK + 2, 343, 39, 0.6, 4, 0.25, m["tray"])
    # Folded edges cast a narrow shadow and conceal the bulbs under the rail.
    for sign in (-1, 1):
        box("inner_lip", CENTRE, y + sign * 18.5, DECK + 12.6, 342, 3.2, 0.9,
            1.4, 0.35, m["steel"])
    if not PREVIEW:
        # Low-reflection tank glass keeps the right pickup clear under the rim light.
        pane = m["glass"].copy()
        pane.node_tree.nodes["Principled BSDF"].inputs["IOR"].default_value = 1.09
        box("window", 0, y, DECK + 13.6, 343.9, 39.9, 1, 4, 0.35, pane)
    label("SPRING TANK", CENTRE * mm, (y + 26) * mm, (DECK + 15) * mm, 6 * mm, m["dark"])
    z = DECK + 8
    countersunk(0, y - 25, DECK + 15, m)
    for side in (-1, 1):
        handle(side * 194, y, DECK, 23, 3.6, m["steel"], vertical=True)
        for dy in (-23.5, 25):
            countersunk(side * 176, y + dy, DECK + 15, m)
        glow(side * 84, y + 18, z + 3, 1.15, 5, (1, 0.43, 0.11))
        transducer(side, y, z, m)
    for row in (-1, 1):
        coil(0, y + row * 8, z, 250, 4.35, 236, 0.41, m["spring"])


def turned(name, origin, side, profile, material):
    part = lathe(name, [(r * mm, d * mm) for r, d in profile], steps=64)
    part.location = tuple(v * mm for v in origin)
    part.rotation_euler.y = side * math.pi / 2
    for face in part.data.polygons:
        face.use_smooth = True
    assign(part, material)


def valve(origin, side, m):
    """Octal bottle. Distances along the axis run from the centre of the cage."""
    cx, y, z = origin

    def x(d):
        return cx + side * d

    def turn(name, profile, finish):
        turned(name, origin, side, profile, m[finish])

    box("socket_foot", x(12), y, UPPER + 4, 7, 28, 16, 2, 0.8, m["nickel"])
    turn("porcelain", [(0, 4), (26, 4), (28, 4.5), (29, 6), (29, 10),
                       (27, 11), (23, 12), (23, 19), (27, 20), (28, 21),
                       (28, 24), (27, 25), (22, 25), (22, 26), (0, 26)], "ceramic")
    turn("socket_band", [(0, 11), (28, 11), (29, 11.6), (29, 16),
                         (28, 16.6), (24, 17), (0, 17)], "steel")
    turn("bakelite", [(0, 27), (25, 27), (26, 27.6), (26, 30), (25.5, 31),
                      (25.4, 44), (25, 45), (24, 45.5), (0, 45.5)], "dark")
    for i in range(8):
        a = i * math.pi / 4
        py, pz = y + 16 * math.sin(a), z + 16 * math.cos(a)
        rod("contact", x(26), py, pz, 2.1, 0.5, m["dark"])
        rod("pin", x(26.5), py, pz, 1.2, 2, m["nickel"])
        wire("stem_lead", [(x(45), y + 6 * math.sin(a), z + 6 * math.cos(a)),
                           (x(53), y + 7 * math.sin(a), z + 6 * math.cos(a)),
                           (x(60), y + 14 * math.sin(a), z + 8 * math.cos(a)),
                           (x(66), y + 14 * math.sin(a), z + 8 * math.cos(a))], 0.39, m["copper"])

    for d in (62, 111):
        rod("mica_spacer", x(d), y, z, 22.4, 0.95, m["mica"])
    for sign in (-1, 1):
        rod("grid_support", x(87), y + sign * 14, z + 8, 0.55, 55, m["copper"])
        rod("support", x(87), y + sign * 14, z - 8, 0.5, 55, m["steel"])
        box("plate_wall", x(86), y + sign * 14.5, z - 9, 46, 1, 18, 0.3, 0.2, m["plate"])
        box("fold", x(86), y + sign * 13, z + 9, 46, 4, 1, 0.3, 0.25, m["plate"])
        for d in (67, 78, 89, 100, 106):
            box("crimp", x(d), y + sign * 12, z + 10, 2, 4, 0.9, 0.3, 0.2, m["nickel"])
    box("plate_back", x(86), y, z - 10, 46, 29, 1, 0.4, 0.2, m["plate"])
    for a, b in ((63, 69), (73, 84), (88, 99), (103, 109)):
        box("plate_face", x((a+b)/2), y, z + 8, b-a, 28, 1, 0.4, 0.3, m["plate"])
    for d in (71, 86, 101):
        for sign in (-1, 1):
            box("slot_end", x(d), y + sign * 9.5, z + 8, 4, 9, 1, 0.2, 0.1, m["plate"])
    # The grid wires break up the direct view of the hot sleeve through the vents.
    for dy in (-3, 3):
        rod("grid", x(86), y + dy, z + 4, 0.38, 48, m["nickel"])
    for d in (77, 95):
        box("pressing", x(d), y, z + 9, 0.8, 24, 0.4, 0.3, 0.18, m["plate"])
    rod("cathode", x(84), y, z, 3.2, 57, m["cathode"])
    for dy in (-2, 0, 2):
        wire("filament", [(x(68), y + dy, z + 4), (x(57), y + dy, z + 4),
                          (x(55), y + dy, z), (x(57), y + dy, z - 4),
                          (x(68), y + dy, z - 4)], 0.46, m["heater"])
    glow(x(57), y, z + 6, 0.075, 4, (1, 0.19, 0.017))
    glow(x(114), y, z, 0.011, 4, (1, 0.17, 0.015))

    def dome(r):
        return [(r * math.cos(i * math.pi / 32), 121 + (r-6) * math.sin(i * math.pi / 32))
                for i in range(16)] + [(0, 115 + r)]

    turn("getter", [(0, 117), (22.5, 117)] + dome(22.5), "getter")
    if not PREVIEW:
        turn("pinch", [(0, 44), (16, 44), (13, 47), (9, 49), (8, 53), (0, 54)], "glass")
        outer = [(21, 44), (23, 46), (24, 50)] + dome(24)
        inner = [(21, 45.5), (22, 47), (22.7, 50)] + dome(22.7)
        turn("envelope", [(0, 44)] + outer + inner[::-1] + [(0, 45.5)], "glass")


def cage(m):
    cx, y = -TANK_EDGE + CAGE_WIDTH / 2, DISPLAY[1]
    box("rolled_rim", cx, y, UPPER, CAGE_WIDTH, 112, 4, 6, 1.5, m["nickel"])
    box("valve_mount", cx, y, UPPER + 3.8, CAGE_WIDTH - 4, 108, 0.7, 5, 0.3, m["aluminium"])
    for side in (-1, 1):
        for dy in (-49, 49):
            x = cx + side * 163
            rod("corner_standoff", x, y + dy, UPPER + 6, 4, 4, m["steel"], "Z")
            screw(x * mm, (y + dy) * mm, (UPPER + 8) * mm, m)
        valve((cx, y, UPPER + 35), side, m)
    for dy in (-46, -14, 11, 46):
        handle(cx, y + dy, UPPER + 4.5, 150, 4, m["steel"])


class PanelLayout(Layout):
    """The control panel sits well above the framework's deck. The editor's camera looks down 3
    degrees off vertical, the knob frames are rendered from straight above, and both aim at
    `target`: at the panel's own height the print around a knob falls on the same pixels in
    both. At the deck's height it would be 1.2 mm apart, which shows as doubled labels."""

    @property
    def target(self):
        target = super().target
        knob = bpy.data.objects.get("knob_dwell")
        if knob is not None:
            target.z = knob.location.z
        return target


def layout():
    def controls(ui):
        tolex()
        m = materials()
        cabinet()
        front = set(bpy.data.objects)
        # Match the tank screw diameter and clear the rounded tread surround.
        inset = 13 / FRONT_SCALE
        for side in (-1, 1):
            countersunk(side * (301 / FRONT_SCALE - inset), inset, DECK, m)
        # One continuous black faceplate under the three printed frames.
        surround("panel", PANEL_Y, PANEL_H, m)
        ink = satin("Satin panel", (0.038, 0.037, 0.039), (0.042, 0.041, 0.044), 0.9, 0, 12)
        if PREVIEW:
            # Workbench uses a single grey for any linked base colour.
            ink = bpy.data.materials["panel_ink"]
        ink.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.15
        box("fascia", CENTRE, PANEL_Y, DECK + 2.1, ROW_WIDTH - 2.6, PANEL_H - 2.6,
            1.2, ROW_RADIUS - 1.3, 0.4, ink)
        existing = set(bpy.data.objects)
        bottom, top, y = 65 * mm, 129 * mm, 93 * mm
        ui.panel("INPUT", -199 * mm, -102 * mm, bottom, top)
        before_toggle = set(bpy.data.objects)
        ui.three_way("toggle_source", "SOURCE", -176 * mm, y, ("BUF", "SC", "HB"))
        # Keep the source lamps inside the fixed toggle patch and its feather.
        for part in set(bpy.data.objects) - before_toggle:
            if part.parent is None and part.name != "label_SOURCE":
                part.location.x = -176 * mm + (part.location.x + 176 * mm) * 0.84
                part.location.y = y + (part.location.y - y) * 0.84
                part.scale *= 0.84
        ui.cont_knob("knob_input", "DRIVE", -126 * mm, y, "-12", "+24", angle=-45)

        ui.panel("REVERB", -98 * mm, 148 * mm, bottom, top)
        ui.step_knob("knob_model", "MODEL", -76 * mm, y, 4, MODEL_RANGE)
        names = ("2 SHORT", "2 LONG", "3 SHORT", "3 LONG")
        ui.step_knob("knob_tank", "TANK", -26 * mm, y, 4, MODEL_RANGE, names)
        for name, dx, dy in zip(names, (-21, -15, 15, 21), (-15, 20, 20, -15)):
            mark = bpy.data.objects["label_" + name]
            mark.location.xy = ((dx - 26) * mm, y + dy * mm)
        # Not straight up at rest: the editor samples the spot above a knob for its N/A tape.
        ui.cont_knob("knob_dwell", "DWELL", 24 * mm, y, "0", "10", angle=40)
        ui.cont_knob("knob_tone", "TONE", 74 * mm, y, "0", "10", angle=27)
        ui.cont_knob("knob_mix", "MIX", 124 * mm, y, "0", "10", angle=-27)

        ui.panel("OUTPUT", 152 * mm, 199 * mm, bottom, top)
        ui.cont_knob("knob_output", "LEVEL", 175 * mm, y, "-36", "+24", angle=27)

        # Match the printed fields to the metal between them.
        for title in ("INPUT", "REVERB", "OUTPUT"):
            assign(bpy.data.objects["panel_" + title], ink)
        # The framework prints at deck height. Raise the complete panel assembly together.
        for part in set(bpy.data.objects) - existing:
            if part.parent is None:
                part.location.z += (DECK - UPPER + 3.3) * mm

        surface = tread(m, ui.paint)
        ui.switch("crash", "CRASH", -SWITCH_X * mm, TREAD_Y * mm, mount=lambda x, y, z: surface)
        ui.switch("reverb", "ON/OFF", SWITCH_X * mm, TREAD_Y * mm, mount=lambda x, y, z: surface)
        for name in ("crash", "reverb"):
            for suffix in ("", "_bezel"):
                bpy.data.objects["led_" + name + suffix].location.y = (TREAD_Y + 12.5) * mm
        spring_tank(m)
        # Transform only roots so the framework can still pose each moving part.
        for part in set(bpy.data.objects) - front:
            if part.parent is None:
                part.location *= FRONT_SCALE
                part.location.z += DECK * (1 - FRONT_SCALE) * mm
                part.scale *= FRONT_SCALE
        cage(m)

    return PanelLayout(__file__, controls, top=(-287 * mm, 287 * mm, 14 * mm, 404 * mm),
                       jack_y=TANK_Y * FRONT_SCALE * mm, display=tuple(d * mm for d in DISPLAY),
                       colour="#3a2719", corner_radius=9 * mm, panel_radius=4 * mm,
                       print_height=1.13, label_lift=1.2 * mm,
                       camera_distance=2.61, frame_size=(1920, 1200))


if __name__ == "__main__":
    main(layout())
