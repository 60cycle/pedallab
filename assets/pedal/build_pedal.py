"""Procedural wah pedal for the plugin UI, built after ref_target.png (top) and ref_side.jpg (heights).

Run headless:
  blender -P assets/pedal/build_pedal.py -- scene           # open the UI scene in the Blender window
  blender -b -P assets/pedal/build_pedal.py -- wire [p] [solid]  # fast layout check: out/wire.png in seconds
  blender -b -P assets/pedal/build_pedal.py -- preview      # contact sheet: heel / mid / toe + side view
  blender -b -P assets/pedal/build_pedal.py -- strip 64     # filmstrip (later step)

Units are metres. Y runs heel (0) -> toe (+L), Z is up, X is the pedal's right side.
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
mm = 0.001

# --- dimensions, measured from ref_target.png and scaled to a 250 mm base ---
L = 250 * mm            # base length
W_HEEL = 92 * mm        # base width at heel (trapezoid like the rocker)
W_TOE = 112 * mm        # base width at toe (the casting widens toward the toe)
H_HEEL = 46 * mm        # base height at heel (above feet), from ref_side.jpg
H_TOE = 34 * mm         # base height at toe
FEET = 6 * mm
PIVOT_Y = 137 * mm      # axle position from the heel (the nuts halfway along the sides)
GAP = 14 * mm           # rocker underside to base top at the axle, at the neutral angle
RK_W_HEEL = 78 * mm     # rocker width at its heel end
RK_W_TOE = 89 * mm      # rocker width at its toe end
RK_BACK = 116 * mm      # rocker length behind the axle (heel end 21 mm from the base heel)
RK_FRONT = 105 * mm     # rocker length in front of the axle (toe end 8 mm from the base toe)
RK_T = 22 * mm          # rocker thickness
RK_BELOW = 4 * mm       # how far the rocker body reaches below the axle
TR_W_HEEL = 66 * mm     # rubber tread width at heel / toe
TR_W_TOE = 81 * mm
TR_HEEL_MARGIN = 22 * mm  # chrome showing beyond the tread at the heel end / toe end
TR_TOE_MARGIN = 12 * mm
N_RIBS = 18

HDRI = "studio.exr"
REFLECT_STRENGTH = 0.9
SOFTBOX = 0.79          # overhead reflection softbox brightness
WORLD_ROT = 320         # HDRI rotation (deg): puts the bright windows top-left
# --- one wide casting: the whole plugin window is a pedal seen from above, the rocker on
# the right and a column of controls on the left ---
DECK_SLOPE = 14 * mm    # the casting's sides slope in this much from the floor to the top
DECK_CORNER = 12 * mm   # corner radius (seen from above)
# The flat top ends MARGIN outside everything on it: panels (left, top), display (top), rocker
# (right, heel). The rocker sits MARGIN right of the panels too, the display matches its width.
MARGIN = 12 * mm
DECK_H = 26 * mm        # deck height above the feet; the pedal body rises above it
PEDAL_X = -25.5 * mm + MARGIN + RK_W_TOE / 2   # rocker centre: MARGIN right of the OUTPUT panel
# Controls on printed panels, every knob the same size, signal flowing left to right:
#   [INPUT] [   WAH   ] [OUTPUT]     Source, Drive | Model, Response, Q, Range | Level, Boost
#   [          AUTO           ]     Mode, Sens, Depth / Attack, Release, Rate
#    (WAH ON/OFF)     (BOOST)       footswitches, nothing else on that row
PANEL_X = {"input": (-269.5 * mm, -213.5 * mm), "wah": (-205.5 * mm, -89.5 * mm),
           "output": (-81.5 * mm, -25.5 * mm), "auto": (-269.5 * mm, -25.5 * mm)}
PANEL_GAP = PANEL_X["wah"][0] - PANEL_X["input"][1]
AUTO_TOP = 157 * mm - PANEL_GAP
BAND_Y = ((157 * mm, 272 * mm), (AUTO_TOP - 116 * mm, AUTO_TOP))   # (bottom, top) of the two panel bands
ROWS = (235 * mm, 186 * mm, AUTO_TOP - 38 * mm, AUTO_TOP - 88 * mm)         # knob rows: two per band, ~50 mm apart
PANEL_TITLE_DY = 7.5 * mm                              # panel names: this far below the panel's top
ROW_FOOT = BAND_Y[1][0] - 28 * mm                                      # footswitch row
KNOB_R = 12 * mm          # flange radius of every knob
PEDAL_Y = -30 * mm        # rocker moved toward the heel edge, so the display fits above its toe
DISPLAY_W, DISPLAY_H = RK_W_TOE, 48 * mm   # bezel, as wide as the rocker's toe; glass 6 mm smaller
                                           # (ends MARGIN above the rocker's toe)
DISPLAY_Y = BAND_Y[0][1] - DISPLAY_H / 2   # chrome bezel top flush with the panels' top
DISPLAY_X = PEDAL_X   # orthographic camera keeps both on the same centreline
TOP_X0 = PANEL_X["input"][0] - MARGIN
TOP_X1 = DISPLAY_X + DISPLAY_W / 2 + MARGIN
TOP_Y1 = BAND_Y[0][1] + MARGIN
TOP_Y0 = ROW_FOOT - 24 * mm
DECK_X0, DECK_X1 = TOP_X0 - DECK_SLOPE, TOP_X1 + DECK_SLOPE   # at the floor
DECK_W = DECK_X1 - DECK_X0
DECK_CX = (DECK_X0 + DECK_X1) / 2
DECK_Y0, DECK_Y1 = TOP_Y0 - DECK_SLOPE, TOP_Y1 + DECK_SLOPE
JACK_Y = 210 * mm

STOP_H = 3 * mm         # heel stop bolt height above the base top

# Rocker rotation about X in degrees (+ lifts the toe). Neutral is parallel to the
# sloping base top; the limits are where the toe touches the base and where the heel
# end lands on the stop bolt.
SLOPE = 0.0             # the rocker sits straight on the flat deck (no raised pedal body)
ANGLE_TOE = -SLOPE - math.degrees(math.asin((GAP - 0.5 * mm) / RK_FRONT))
ANGLE_HEEL = -SLOPE + math.degrees(math.asin((GAP - STOP_H - 0.5 * mm) / (RK_BACK - 10 * mm)))


def base_top(y):
    """Surface under the rocker: the deck top, flat."""
    return FEET + DECK_H


AXLE_Z = base_top(PIVOT_Y) + GAP + RK_BELOW


# ---------------------------------------------------------------- helpers
def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mesh_obj(name, bm):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    return ob


def rounded_box(name, sx, sy, sz, corner_r, edge_r, taper=1.0, segs=8, top_inset=0.0):
    """Box centred in X/Y, z from 0..sz; vertical edges rounded with corner_r,
    remaining edges by a bevel modifier of edge_r. taper scales X at +Y.
    top_inset > 0 slopes the sides: the top is that much smaller on every side."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * sx, v.co.y * sy, (v.co.z + 0.5) * sz))
        t = v.co.y / sy + 0.5
        v.co.x *= 1.0 + (taper - 1.0) * t
    vertical = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) > 1e-9]
    bmesh.ops.bevel(bm, geom=vertical, offset=corner_r, segments=segs, profile=0.5, affect="EDGES")
    if top_inset:   # every vertex is on a corner arc: move the top arcs' centres inward
        for v in bm.verts:
            if v.co.z > sz / 2:
                v.co.x -= math.copysign(top_inset, v.co.x)
                v.co.y -= math.copysign(top_inset, v.co.y - 0.0)
    ob = mesh_obj(name, bm)
    if edge_r > 0:
        bev = ob.modifiers.new("edges", "BEVEL")
        bev.width = edge_r
        bev.segments = 4
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(30)
        bev.harden_normals = True
    return ob


def cylinder(name, r, depth, loc, rot=(0, 0, 0), verts=32):
    bpy.ops.mesh.primitive_cylinder_add(radius=r, depth=depth, location=loc, rotation=rot, vertices=verts)
    ob = bpy.context.object
    ob.name = name
    bpy.ops.object.shade_smooth()
    return ob


def assign(ob, mat):
    ob.data.materials.clear()
    ob.data.materials.append(mat)


# ---------------------------------------------------------------- materials
class Nodes:
    """Small helper for building shader graphs tersely."""

    def __init__(self, m):
        self.nt = m.node_tree
        self.bsdf = self.nt.nodes["Principled BSDF"]

    def new(self, kind, **inputs):
        n = self.nt.nodes.new(kind)
        for k, v in inputs.items():
            n.inputs[k].default_value = v
        return n

    def link(self, a, b):
        self.nt.links.new(a, b)

    def remap(self, src, a, b, c=0.0, d=1.0):
        n = self.new("ShaderNodeMapRange")
        n.inputs["From Min"].default_value, n.inputs["From Max"].default_value = a, b
        n.inputs["To Min"].default_value, n.inputs["To Max"].default_value = c, d
        self.link(src, n.inputs["Value"])
        return n.outputs["Result"]

    def math(self, op, a, b):
        n = self.new("ShaderNodeMath")
        n.operation = op
        n.use_clamp = True
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                self.link(v, n.inputs[i])
        return n.outputs[0]

    def mix(self, fac, a, b):
        n = self.new("ShaderNodeMix")
        n.data_type = "RGBA"
        self.link(fac, n.inputs[0])
        for i, v in ((6, a), (7, b)):
            if isinstance(v, tuple):
                n.inputs[i].default_value = v
            else:
                self.link(v, n.inputs[i])
        return n.outputs[2]

    def noise(self, scale, detail=4.0, coords="Object"):
        tc = self.new("ShaderNodeTexCoord")
        n = self.new("ShaderNodeTexNoise", Scale=scale, Detail=detail)
        self.link(tc.outputs[coords], n.inputs["Vector"])
        return n.outputs["Fac"]

    def cavity(self, distance):
        """1 in crevices and corners, 0 on open surfaces."""
        ao = self.new("ShaderNodeAmbientOcclusion", Distance=distance)
        return self.remap(ao.outputs["AO"], 0.4, 1.0, 1.0, 0.0)

    def edges(self, radius, lo=0.02, hi=0.15):
        """1 on convex rounded edges (bevel-node normal vs true normal)."""
        bev = self.new("ShaderNodeBevel", Radius=radius)
        geo = self.new("ShaderNodeNewGeometry")
        dot = self.new("ShaderNodeVectorMath")
        dot.operation = "DOT_PRODUCT"
        self.link(bev.outputs["Normal"], dot.inputs[0])
        self.link(geo.outputs["Normal"], dot.inputs[1])
        return self.remap(self.math("SUBTRACT", 1.0, dot.outputs["Value"]), lo, hi)


def mat_base():
    """Black crinkle-painted casting: rubbed and chipped edges, dust in the corners."""
    m = bpy.data.materials.new("base_wrinkle")
    N = Nodes(m)
    tc = N.new("ShaderNodeTexCoord")
    mp = N.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (6.0, 6.0, 6.0)      # one tile ~ 170 mm: finer crinkle grain
    mp.inputs["Location"].default_value = (0.5, 0.05, 0.5)  # keep tile seams off the visible heel area
    tex = N.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(HERE, "tex_base.jpg"))
    tex.projection = "BOX"
    tex.projection_blend = 0.3
    N.link(tc.outputs["Object"], mp.inputs["Vector"])
    N.link(mp.outputs["Vector"], tex.inputs["Vector"])

    edge = N.edges(2.0 * mm)
    chip_noise = N.noise(140.0, 10.0)
    chips = N.math("MULTIPLY", edge, N.remap(chip_noise, 0.62, 0.66))          # bare metal at the edges
    rubbed = N.math("MULTIPLY", edge, N.remap(N.noise(30.0), 0.4, 0.7, 0.2, 0.8))
    dust = N.math("MULTIPLY", N.cavity(8 * mm), N.remap(N.noise(60.0, 8.0), 0.35, 0.7, 0.2, 0.85))
    specks = N.remap(N.noise(400.0, 2.0), 0.74, 0.77, 0.0, 0.35)                 # fine dust specks

    dark = N.new("ShaderNodeMix")
    dark.data_type = "RGBA"
    dark.blend_type = "MULTIPLY"
    dark.inputs[0].default_value = 1.0
    N.link(tex.outputs["Color"], dark.inputs[6])
    dark.inputs[7].default_value = (0.2, 0.2, 0.2, 1)                        # near-black paint
    col = N.mix(N.math("MULTIPLY", rubbed, 0.5), dark.outputs[2], (0.03, 0.03, 0.03, 1))
    col = N.mix(N.math("MULTIPLY", N.math("MAXIMUM", dust, specks), 0.5), col, (0.1, 0.095, 0.09, 1))
    col = N.mix(chips, col, (0.42, 0.41, 0.39, 1))
    N.link(col, N.bsdf.inputs["Base Color"])
    N.link(chips, N.bsdf.inputs["Metallic"])

    N.bsdf.inputs["Specular IOR Level"].default_value = 0.42
    rough = N.remap(tex.outputs["Color"], 0.0, 1.0, 0.48, 0.32)
    rough = N.math("SUBTRACT", rough, N.math("MULTIPLY", rubbed, 0.2))           # polished by feet
    rough = N.math("MAXIMUM", rough, N.math("MULTIPLY", dust, 0.95))
    N.link(rough, N.bsdf.inputs["Roughness"])

    bump = N.new("ShaderNodeBump", Strength=0.6, Distance=0.0004)
    N.link(N.noise(950, 3), bump.inputs["Height"])
    N.link(bump.outputs["Normal"], N.bsdf.inputs["Normal"])
    return m


def mat_chrome(worn=False):
    """Used chrome: hairline scratches, smudges and fingerprints, grime in the corners."""
    m = bpy.data.materials.new("chrome")
    N = Nodes(m)
    N.bsdf.inputs["Metallic"].default_value = 1.0
    tc = N.new("ShaderNodeTexCoord")
    mp = N.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (11.0, 11.0, 11.0)  # fine hairlines: one image copy ~ 45 mm
    tex = N.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(HERE, "tex_scratch.jpg"))
    tex.image.colorspace_settings.name = "Non-Color"
    tex.projection = "BOX"
    tex.projection_blend = 0.3
    N.link(tc.outputs["Object"], mp.inputs["Vector"])
    N.link(mp.outputs["Vector"], tex.inputs["Vector"])

    scratches = N.remap(tex.outputs["Color"], 0.05, 0.6, 0.0, 0.7)
    if worn:
        # Tilt the tile away from the long edges so the same gouges don't repeat
        # across the heel. Fade groups of marks and scatter shorter cross-scuffs.
        mp.inputs["Rotation"].default_value[2] = math.radians(27)
        mp.inputs["Scale"].default_value = (10, 12, 11)
        pressure = N.remap(N.noise(64, 3), 0.31, 0.58, 0.12, 1)
        scratches = N.math("MULTIPLY", scratches, pressure)
        cross = N.new("ShaderNodeMapping")
        cross.inputs["Rotation"].default_value[2] = math.radians(-38)
        cross.inputs["Scale"].default_value = (16, 21, 17)
        cross.inputs["Location"].default_value = (0.32, 0.65, 0)
        fine = N.new("ShaderNodeTexImage")
        fine.image = tex.image
        fine.projection, fine.projection_blend = "BOX", 0.3
        N.link(tc.outputs["Object"], cross.inputs["Vector"])
        N.link(cross.outputs["Vector"], fine.inputs["Vector"])
        scuffs = N.remap(fine.outputs["Color"], 0.08, 0.65, 0, 0.43)
        clustered = N.remap(N.noise(112, 3), 0.44, 0.65, 0, 1)
        scratches = N.math("MAXIMUM", scratches, N.math("MULTIPLY", scuffs, clustered))

    smudge = N.remap(N.noise(18.0, 6.0), 0.5, 0.72, 0.0, 0.8)                  # finger smears
    prints = smudge
    grime = N.math("MULTIPLY", N.cavity(5 * mm), N.remap(N.noise(50.0, 6.0), 0.3, 0.7, 0.5, 1.0))

    col = N.mix(N.math("MULTIPLY", scratches, 0.5), (0.8, 0.82, 0.85, 1), (0.62, 0.63, 0.65, 1))
    col = N.mix(grime, col, (0.06, 0.055, 0.05, 1))
    mul = lambda a, b: N.math("MULTIPLY", a, b)
    add = lambda a, b: N.math("ADD", a, b)
    dull = N.math("MAXIMUM", mul(grime, 0.8), mul(scratches, 0.7))
    rough = N.math("MAXIMUM", add(0.05, mul(scratches, 0.5)), mul(prints, 0.2))

    def finish(shader, color, tarnish, roughness):
        N.link(color, shader.inputs["Base Color"])
        N.link(N.math("SUBTRACT", 1.0, tarnish), shader.inputs["Metallic"])
        N.link(N.math("MAXIMUM", roughness, mul(grime, 0.8)), shader.inputs["Roughness"])

    if worn:
        # Keep a sharp reflection underneath the diffuse wear by mixing complete finishes.
        polished = N.new("ShaderNodeBsdfPrincipled")
        finish(polished, col, dull, rough)
        blend = N.new("ShaderNodeMixShader")
        blend.inputs[0].default_value = 0.10
        N.link(polished.outputs["BSDF"], blend.inputs[1])
        N.link(N.bsdf.outputs["BSDF"], blend.inputs[2])
        N.link(blend.outputs[0], N.nt.nodes["Material Output"].inputs["Surface"])

        # Patchy oxide film across the flats, burnished back to chrome on high edges.
        grain = N.noise(1450, 3)
        cloud = add(mul(N.noise(48, 6), 0.64), mul(N.noise(280, 4), 0.36))
        oxide = mul(N.remap(cloud, 0.34, 0.67, 0.09, 0.95),
                    N.remap(N.edges(1.7 * mm), 0, 1, 1, 0.14))
        dirt = add(mul(grime, N.remap(grain, 0.3, 0.68, 0.3, 1)),
                   mul(N.remap(grain, 0.68, 0.76), oxide))

        def fingertip(x, y, angle):
            # Elliptical ridges broken up by uneven contact and sliding.
            local = N.new("ShaderNodeMapping")
            local.vector_type = "TEXTURE"
            local.inputs["Location"].default_value = (x * mm, y * mm, RK_T)
            local.inputs["Rotation"].default_value[2] = math.radians(angle)
            local.inputs["Scale"].default_value = (7 * mm, 10 * mm, 3 * mm)
            N.link(tc.outputs["Object"], local.inputs["Vector"])
            radius = N.new("ShaderNodeVectorMath")
            radius.operation = "LENGTH"
            N.link(local.outputs[0], radius.inputs[0])
            mask = N.remap(radius.outputs["Value"], 0.28, 1.12, 1, 0)
            wave = N.new("ShaderNodeTexWave", Scale=5.1, Distortion=3.0, Detail=2.0)
            wave.wave_type = "RINGS"
            wave.rings_direction = "Z"
            N.link(local.outputs[0], wave.inputs["Vector"])
            return mul(mask, N.remap(wave.outputs["Fac"], 0.1, 0.9, 0.26, 1))

        oil = add(fingertip(-19, -99, -32), fingertip(24, 104, 24))
        oil = mul(oil, N.remap(N.noise(350), 0.29, 0.65, 0.08, 1))
        col = N.mix(oxide, col, (0.44, 0.45, 0.435, 1))
        col = N.mix(dirt, col, (0.083, 0.058, 0.033, 1))
        film = add(mul(oxide, 0.33), mul(oil, 0.25))
        dull = add(dull, add(film, mul(dirt, 0.68)))
        rough = add(rough, add(film, mul(grain, 0.085)))
        bump = N.new("ShaderNodeBump", Strength=0.16, Distance=0.00006)
        N.link(grain, bump.inputs["Height"])
        N.link(bump.outputs["Normal"], N.bsdf.inputs["Normal"])

    finish(N.bsdf, col, dull, rough)
    return m


def mat_rubber():
    """Black rubber with dust settled in the grooves and a smoother worn zone under the foot."""
    m = bpy.data.materials.new("rubber")
    nt = m.node_tree
    N, link = nt.nodes, nt.links.new
    bsdf = N["Principled BSDF"]
    bsdf.inputs["Specular IOR Level"].default_value = 0.3

    def mix(fac, a, b):
        n = N.new("ShaderNodeMix")
        n.data_type = "RGBA"
        link(fac, n.inputs[0])
        for i, v in ((6, a), (7, b)):
            if isinstance(v, tuple):
                n.inputs[i].default_value = v
            else:
                link(v, n.inputs[i])
        return n.outputs[2]

    def remap(src, a, b, c, d):
        n = N.new("ShaderNodeMapRange")
        n.inputs["From Min"].default_value, n.inputs["From Max"].default_value = a, b
        n.inputs["To Min"].default_value, n.inputs["To Max"].default_value = c, d
        link(src, n.inputs["Value"])
        return n.outputs["Result"]

    tc = N.new("ShaderNodeTexCoord")
    ao = N.new("ShaderNodeAmbientOcclusion")      # low in the grooves between ribs
    ao.inputs["Distance"].default_value = 0.002
    blotch = N.new("ShaderNodeTexNoise")           # uneven dust
    blotch.inputs["Scale"].default_value = 40.0
    blotch.inputs["Detail"].default_value = 6.0
    link(tc.outputs["Object"], blotch.inputs["Vector"])
    wear = N.new("ShaderNodeTexNoise")             # large worn patch where the foot rests
    wear.inputs["Scale"].default_value = 7.0
    link(tc.outputs["Object"], wear.inputs["Vector"])

    groove = remap(ao.outputs["AO"], 0.35, 1.0, 1.0, 0.0)
    dust_b = remap(blotch.outputs["Fac"], 0.4, 0.75, 0.1, 0.5)
    dust = N.new("ShaderNodeMath")
    dust.operation = "MULTIPLY"
    dust.use_clamp = True
    link(groove, dust.inputs[0])
    link(dust_b, dust.inputs[1])
    dust_add = N.new("ShaderNodeMath")              # a light film of dust everywhere
    dust_add.operation = "ADD"
    dust_add.use_clamp = True
    link(dust.outputs[0], dust_add.inputs[0])
    link(remap(blotch.outputs["Fac"], 0.6, 0.85, 0.0, 0.03), dust_add.inputs[1])

    worn = remap(wear.outputs["Fac"], 0.45, 0.65, 0.0, 1.0)
    base_col = mix(worn, (0.011, 0.012, 0.014, 1), (0.034, 0.032, 0.029, 1))
    link(mix(dust_add.outputs[0], base_col, (0.085, 0.08, 0.075, 1)), bsdf.inputs["Base Color"])
    rough = remap(worn, 0.0, 1.0, 0.68, 0.36)
    r = N.new("ShaderNodeMath")
    r.operation = "MAXIMUM"
    link(rough, r.inputs[0])
    link(remap(dust_add.outputs[0], 0.0, 1.0, 0.0, 0.95), r.inputs[1])
    link(r.outputs[0], bsdf.inputs["Roughness"])

    noise = N.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 900.0
    bump = N.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.25
    bump.inputs["Distance"].default_value = 0.0002
    link(tc.outputs["Object"], noise.inputs["Vector"])
    link(noise.outputs["Fac"], bump.inputs["Height"])
    link(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def mat_led():
    m = bpy.data.materials.new("led")
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (1.0, 0.45, 0.08, 1)
    b.inputs["Roughness"].default_value = 0.15
    b.inputs["Emission Color"].default_value = (1.0, 0.42, 0.06, 1)
    b.inputs["Emission Strength"].default_value = 6.0
    return m


def mat_floor():
    """Wooden floor boards from tex_floor.jpg (2336 x 1752 px, 10.5 boards top to bottom),
    scaled to FLOOR_BOARD_W a board, boards running across the window."""
    m = bpy.data.materials.new("floor")
    n = Nodes(m)
    tc = n.new("ShaderNodeTexCoord")
    mp = n.new("ShaderNodeMapping")
    h = FLOOR_BOARDS * FLOOR_BOARD_W           # texture height in metres
    mp.inputs["Scale"].default_value = (1 / (h * 2336 / 1752), 1 / h, 1)
    tex = n.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(HERE, "tex_floor.jpg"))
    tex.extension = "REPEAT"
    n.link(tc.outputs["Object"], mp.inputs["Vector"])
    n.link(mp.outputs["Vector"], tex.inputs["Vector"])
    hs = n.new("ShaderNodeHueSaturation", Saturation=FLOOR_SAT, Value=FLOOR_VALUE)   # scales, keeps contrast
    n.link(tex.outputs["Color"], hs.inputs["Color"])
    n.link(hs.outputs["Color"], n.bsdf.inputs["Base Color"])
    n.bsdf.inputs["Roughness"].default_value = 0.6
    bump = n.new("ShaderNodeBump", Strength=0.15, Distance=0.002)
    n.link(tex.outputs["Color"], bump.inputs["Height"])
    n.link(bump.outputs["Normal"], n.bsdf.inputs["Normal"])
    return m


FLOOR_BOARDS = 10.5
FLOOR_BOARD_W = 0.075    # m
FLOOR_VALUE = 0.26
FLOOR_SAT = 0.85


def mat_plain(name, rgb, rough, metal=0.0):
    m = bpy.data.materials.new(name)
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    return m


# ---------------------------------------------------------------- model
def build():
    M = dict(base=mat_base(), chrome=mat_chrome(), rubber=mat_rubber(),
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
    deck = rounded_box("deck", DECK_W, deck_len, DECK_H, DECK_CORNER, 3 * mm, top_inset=DECK_SLOPE)
    deck.location = (DECK_CX, (DECK_Y0 + DECK_Y1) / 2, FEET)
    assign(deck, M["base"])
    plate = rounded_box("bottom_plate", DECK_W - 3 * mm, deck_len - 3 * mm, 1.5 * mm, DECK_CORNER - 1.5 * mm, 0.5 * mm)
    plate.location = (DECK_CX, (DECK_Y0 + DECK_Y1) / 2, FEET - 1.5 * mm)
    assign(plate, M["plate"])
    for fx in (-1, 1):
        for fy in (DECK_Y0 + 30 * mm, DECK_Y1 - 30 * mm):
            f = cylinder("foot", 8 * mm, FEET - 1.5 * mm, (DECK_CX + fx * (DECK_W / 2 - 28 * mm), fy, (FEET - 1.5 * mm) / 2))
            assign(f, M["feet"])

    # jacks on the deck sides: input left, output right (toward the toe, like most pedals)
    jack_in = DECK_SLOPE * 13 * mm / DECK_H   # the slope at the jack's height (13 mm above the feet)
    edge = {-1: -DECK_X0 - jack_in, 1: DECK_X1 - jack_in}   # distance of each side from x = 0
    for sx in (-1, 1):
        x = sx * (edge[sx] + 0.5 * mm)
        j = cylinder("jack_nut", 7.5 * mm, 3 * mm, (x, JACK_Y, FEET + 13 * mm), rot=(0, math.pi / 2, 0), verts=6)
        assign(j, M["nickel"])
        h = cylinder("jack_hole", 4 * mm, 3.2 * mm, (x + sx * 0.2 * mm, JACK_Y, FEET + 13 * mm),
                     rot=(0, math.pi / 2, 0))
        assign(h, M["feet"])

    controls(M, deck_top)
    for sx in (-1, 1):
        guitar_cable(sx, edge[sx], JACK_Y, FEET + 13 * mm, M)

    # heel stop bolt the rocker rests on at heel-down
    sy = PEDAL_Y + PIVOT_Y - RK_BACK + 10 * mm
    stop = cylinder("heel_stop", 4 * mm, STOP_H, (PEDAL_X, sy, base_top(sy) + STOP_H / 2), verts=6)
    assign(stop, M["nickel"])

    # hinge hidden under the rocker, as on most pedals: a bracket from the base top to the axle
    hb = rounded_box("hinge_bracket", 40 * mm, 14 * mm, AXLE_Z - base_top(PIVOT_Y) + 2 * mm, 2 * mm, 0.5 * mm)
    hb.location = (PEDAL_X, PEDAL_Y + PIVOT_Y, base_top(PIVOT_Y) - 1 * mm)
    assign(hb, M["plate"])

    # rocker: everything parented to an empty at the axle, so one rotation drives it
    pivot = bpy.data.objects.new("rocker_pivot", None)
    bpy.context.collection.objects.link(pivot)
    pivot.location = (PEDAL_X, PEDAL_Y + PIVOT_Y, AXLE_Z)

    rk_len = RK_BACK + RK_FRONT
    rk_cy = (RK_FRONT - RK_BACK) / 2
    frame = rounded_box("rocker_frame", RK_W_HEEL, rk_len, RK_T, 9 * mm, 3.5 * mm, taper=RK_W_TOE / RK_W_HEEL)
    frame.location = (0, rk_cy, -RK_BELOW)
    assign(frame, mat_chrome(worn=True))

    # tread area: tapered, more chrome at the heel end than at the toe end
    tr_y0, tr_y1 = -RK_BACK + TR_HEEL_MARGIN, RK_FRONT - TR_TOE_MARGIN
    tr_len, tr_cy = tr_y1 - tr_y0, (tr_y0 + tr_y1) / 2
    top = -RK_BELOW + RK_T
    cut = rounded_box("recess_cutter", TR_W_HEEL + 1 * mm, tr_len + 1 * mm, 10 * mm, 5 * mm, 0,
                      taper=(TR_W_TOE + 1 * mm) / (TR_W_HEEL + 1 * mm))
    cut.location = (0, tr_cy, top - 3 * mm)
    cut.hide_render = True
    cut.display_type = "WIRE"
    bmod = frame.modifiers.new("recess", "BOOLEAN")
    bmod.operation = "DIFFERENCE"
    bmod.object = cut
    frame.modifiers.move(frame.modifiers.find("recess"), 0)

    slab = rounded_box("tread", TR_W_HEEL, tr_len, 1.2 * mm, 4.5 * mm, 0.4 * mm, taper=TR_W_TOE / TR_W_HEEL)
    slab.location = (0, tr_cy, top - 3 * mm)
    assign(slab, M["rubber"])
    # Break the tread into banks with drainage slots across the taper.
    banks = []
    for a, b in ((0, 0.23), (0.23, 0.50), (0.50, 0.77), (0.77, 1)):
        width = TR_W_HEEL - 5 * mm
        delta = TR_W_TOE - TR_W_HEEL
        rib = ribs(tr_y0 + a * tr_len + 1.6 * mm, tr_y0 + b * tr_len - 1.6 * mm,
                   width + delta * a, width + delta * b, 2.45 * mm)
        rib.location = (0, 0, top - 1.8 * mm)
        assign(rib, M["rubber"])
        banks.append(rib)

    for ob in (frame, cut, slab, *banks):
        ob.parent = pivot
    return pivot


def ribs(y0, y1, w0, w1, h):
    """N_RIBS bars fanning out with the tread taper: rounded tops, narrow deep grooves."""
    bm = bmesh.new()
    for i in range(N_RIBS):
        t = i / (N_RIBS - 1)
        corners = []
        for y, w in ((y0, w0), (y1, w1)):
            pitch = w / (N_RIBS - 1 + 0.72)
            xc = -w / 2 + pitch * (0.36 + i)
            hw = pitch * 0.36
            corners.append((y, xc - hw, xc + hw))
        vs = []
        for z in (0.0, h):
            for (y, xl, xr) in corners:
                vs += [bm.verts.new((xl, y, z)), bm.verts.new((xr, y, z))]
        # vs: z0: heel L,R, toe L,R ; z1: heel L,R, toe L,R
        a, b, c, d, e, f, g, k = vs
        for quad in ((a, c, d, b), (e, f, k, g), (a, b, f, e), (c, g, k, d), (a, e, g, c), (b, d, k, f)):
            bm.faces.new(quad)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = mesh_obj("ribs", bm)
    bev = ob.modifiers.new("round", "BEVEL")
    bev.width = 0.8 * mm
    bev.segments = 3
    bev.limit_method = "ANGLE"
    bev.angle_limit = math.radians(40)
    bev.harden_normals = True
    return ob


def label(text, x, y, z, size, mat, rot=0.0):
    """Screen-printed text lying flat on the deck."""
    cu = bpy.data.curves.new(text, "FONT")
    cu.body = text
    cu.size = size * 1.06
    cu.align_x = "CENTER"
    cu.align_y = "CENTER"
    cu.extrude = 0.00003
    cu.space_character = 1.15
    ob = bpy.data.objects.new("label_" + text, cu)
    bpy.context.collection.objects.link(ob)
    ob.location = (x, y, z + 0.00006)
    ob.rotation_euler = (0, 0, rot)
    ob.data.materials.append(mat)
    return ob


def print_ticks(x, y, z, r, n, a0, a1, mat, dots=False):
    """Printed scale around a knob, angles in degrees, 0 = up, clockwise positive."""
    for i in range(n):
        a = math.radians(a0 + (a1 - a0) * i / (n - 1))
        px, py = x + r * math.sin(a), y + r * math.cos(a)
        if dots:
            ob = cylinder("dot", 0.7 * mm, 0.06 * mm, (px, py, z + 0.03 * mm), verts=12)
        else:
            bpy.ops.mesh.primitive_cube_add(size=1, location=(px, py, z + 0.03 * mm))
            ob = bpy.context.object
            ob.scale = (0.55 * mm, 2.6 * mm if i in (0, n - 1, n // 2) else 1.8 * mm, 0.06 * mm)
            ob.rotation_euler = (0, 0, -a)
        assign(ob, mat)


def lathe(name, profile, steps=128):
    """Solid of revolution about Z from a (radius, z) profile running from the axis back to it."""
    bm = bmesh.new()
    rings = []
    for k in range(steps):
        a = 2 * math.pi * k / steps
        rings.append([bm.verts.new((rad * math.cos(a), rad * math.sin(a), z)) for rad, z in profile])
    for k in range(steps):
        r0, r1 = rings[k], rings[(k + 1) % steps]
        for i in range(len(profile) - 1):
            quad = [r0[i], r1[i], r1[i + 1], r0[i + 1]]
            if profile[i][0] == 0 and profile[i + 1][0] == 0:
                continue
            bm.faces.new(quad if len({v.index for v in quad}) == 4 else quad)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return mesh_obj(name, bm)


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
    metal = mat_plain("Spun aluminium", (0.62, 0.60, 0.55), 0.32, 0.52)
    n = metal.node_tree

    def node(t):
        return n.nodes.new("ShaderNode" + t)

    def link(a, b, i=0):
        n.links.new(a.outputs[1 if getattr(a, "operation", "") == "DOT_PRODUCT" else 0], b.inputs[i])

    tc = node("TexCoord")
    sep = node("SeparateXYZ")
    n.links.new(tc.outputs["Object"], sep.inputs[0])
    comb = node("CombineXYZ")
    link(sep, comb)
    n.links.new(sep.outputs[1], comb.inputs[1])
    norm = node("VectorMath")
    norm.operation = "NORMALIZE"
    link(comb, norm)
    dot = node("VectorMath")
    dot.operation = "DOT_PRODUCT"
    link(norm, dot)
    dot.inputs[1].default_value = (0.94, 0.34, 0)

    def op(t, a, b):
        o = node("Math")
        o.operation = t
        link(a, o)
        if isinstance(b, float):
            o.inputs[1].default_value = b
        else:
            link(b, o, 1)
        return o

    length = node("VectorMath")
    length.operation = "LENGTH"
    link(comb, length)
    freq = node("Math")
    freq.operation = "MULTIPLY"
    freq.inputs[1].default_value = 30000
    n.links.new(length.outputs[1], freq.inputs[0])
    val = op(
        "ADD",
        op("ADD", op("MULTIPLY", op("COSINE", op("MULTIPLY", dot, 6.28), 0.0), 0.34), 0.62),
        op("MULTIPLY", op("SINE", freq, 0.0), 0.055),
    )
    shader = n.nodes["Principled BSDF"]
    n.links.new(val.outputs[0], shader.inputs["Base Color"])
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


def screw(x, y, z, M):
    """Phillips pan-head screw, nickel, slightly proud of the deck."""
    bpy.ops.mesh.primitive_uv_sphere_add(radius=3.6 * mm, location=(x, y, z), segments=48, ring_count=24)
    head = bpy.context.object
    head.scale.z = 0.38
    bpy.ops.object.shade_smooth()
    assign(head, M["nickel"])
    washer = cylinder("screw_washer", 4.4 * mm, 0.5 * mm, (x, y, z + 0.25 * mm), verts=48)
    assign(washer, M["nickel"])
    for a in (45, 135):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z + 1.25 * mm))
        slot = bpy.context.object
        slot.scale = (4.0 * mm, 0.7 * mm, 0.5 * mm)
        slot.rotation_euler = (0, 0, math.radians(a))
        assign(slot, M["feet"])


def print_line(x0, y0, x1, y1, z, w, mat):
    bpy.ops.mesh.primitive_cube_add(size=1, location=((x0 + x1) / 2, (y0 + y1) / 2, z + 0.03 * mm))
    ob = bpy.context.object
    ob.scale = (math.hypot(x1 - x0, y1 - y0), w, 0.06 * mm)
    ob.rotation_euler = (0, 0, math.atan2(y1 - y0, x1 - x0))
    assign(ob, mat)


def label_left(text, x, y, z, size, mat):
    ob = label(text, x, y, z, size, mat)
    ob.data.align_x = "LEFT"
    return ob


def guitar_cable(sx, hw, jy, jz, M):
    """Straight 1/4" plug in the side jack; the cable leaves sideways, bends toward the toe
    (the amp) and settles on the floor. sx = -1 left (input), +1 right (output)."""

    def along_x(name, r, length, x0, mat, verts=48, bevel=0.0):
        ob = cylinder(name, r, length, (sx * (x0 + length / 2), jy, jz), rot=(0, math.pi / 2, 0), verts=verts)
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
    bpy.context.collection.objects.link(ob)
    assign(ob, nickel)
    cr = 3.35 * mm
    pts = [
        (sx * (x + t * mm), jy + y * mm * (1 if sx < 0 else -0.78), z * mm)
        for t, y, z in [(38, 0, 19), (58, 0, 19), (80, 0, 19), (92, 1, 15), (111, 19, 3.35), (165, 66, 3.35)]
    ]
    cu = bpy.data.curves.new("cable", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = cr
    cu.bevel_resolution = 4
    cu.use_fill_caps = True
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for bp, p in zip(sp.bezier_points, pts):
        bp.co = p
        bp.handle_left_type = bp.handle_right_type = "AUTO"
        if abs(p[0]) - x < 0.081:
            bp.handle_left_type = bp.handle_right_type = "FREE"
            bp.handle_left = Vector(p) - Vector((sx * 0.005, 0, 0))
            bp.handle_right = Vector(p) + Vector((sx * 0.005, 0, 0))
    ob = bpy.data.objects.new("cable", cu)
    bpy.context.collection.objects.link(ob)
    ob.data.materials.append(M["cable"])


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


def controls(M, deck_top):
    """Printed panels left of the rocker, signal flowing left to right: INPUT, WAH, OUTPUT, the
    AUTO panel below them across the full width, then a row of two footswitches (boost, wah
    on/off). Every knob is the same size with its name the same distance below it. The display
    sits above the rocker."""
    paint = M["paint"]
    ink = mat_plain("panel_ink", (0.03, 0.03, 0.032), 0.9)   # matte: must not mirror the softbox
    ink.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.15
    z = deck_top
    TITLE, TITLE_DY = 4.4 * mm, 22.5 * mm    # every control's name: same size, just under the end values
    END, TICK_R = 3.0 * mm, 17 * mm

    def title(text, x, y):
        label(text, x, y - TITLE_DY, z, TITLE, paint)

    def cont_knob(name, text, x, y, lo, hi, angle=-KNOB_RANGE):
        """Continuous knob: 11 ticks over -135..+135 and the end values."""
        knob(name, x, y, z, KNOB_R, angle, M)
        print_ticks(x, y, z, TICK_R, 11, -KNOB_RANGE, KNOB_RANGE, paint)
        for t, a in ((lo, -140), (hi, 140)):
            ar = math.radians(a)
            label(t, x + 22.5 * mm * math.sin(ar), y + 22.5 * mm * math.cos(ar) - 1.0 * mm, z, END, paint)
        title(text, x, y)

    def step_knob(name, text, x, y, steps, rng, names=None):
        """Stepped knob: a dot per position, optionally named."""
        knob(name, x, y, z, KNOB_R, -rng, M)
        print_ticks(x, y, z, TICK_R, steps, -rng, rng, paint, dots=True)
        for i, t in enumerate(names or ()):
            a = math.radians(-rng + 2 * rng * i / (steps - 1))
            label(t, x + 23.5 * mm * math.sin(a), y + 23.5 * mm * math.cos(a) - 0.8 * mm, z, END, paint)
        title(text, x, y)

    def three_way(name, text, x, y, names):
        """Vertical 3-way toggle with an LED for each position and a printed line to it; the
        group is centred on x (the toggle sits left of it, the LEDs and names right)."""
        tx = x - 9 * mm
        toggle(tx, y, z, 0, M, name)
        for i, (t, dy) in enumerate(zip(names, (10.5 * mm, 0.0, -10.5 * mm))):
            lx, ly = tx + 15.5 * mm, y + dy
            print_line(tx + 6.5 * mm, y + dy * 0.35, lx - 3.2 * mm, ly, z, 0.35 * mm, paint)
            indicator(f"led_{name}_{i}", lx, ly, z, M)
            label_left(t, lx + 4.5 * mm, ly, z, END + 0.4 * mm, paint)
        set_lit(bpy.data.objects[f"led_{name}_1"], True)
        title(text, x, y)

    def panel(text, x0, x1, y0, y1):
        """A printed panel: a slightly lighter field with a thin light outline, its name
        centred inside along the top."""
        w, h, cx, cy = x1 - x0, y1 - y0, (x0 + x1) / 2, (y0 + y1) / 2
        # thinner than the print on top (ticks and dots are 0.06 mm, labels from 0.03 mm up)
        line = rounded_box("panel_line_" + text, w, h, 0.01 * mm, 4 * mm, 0)
        line.location = (cx, cy, z)
        assign(line, paint)
        fill = rounded_box("panel_" + text, w - 0.8 * mm, h - 0.8 * mm, 0.02 * mm, 3.6 * mm, 0)
        fill.location = (cx, cy, z)
        assign(fill, ink)
        # the name inside along the top, bigger than the control names and letter-spaced
        lab = label(text, cx, y1 - PANEL_TITLE_DY, z, 5.0 * mm, paint)
        lab.data.space_character = 1.4

    def at(key, frac):
        x0, x1 = PANEL_X[key]
        return x0 + (x1 - x0) * frac

    (b1_lo, b1_hi), (b2_lo, b2_hi) = BAND_Y
    for key, text in (("input", "INPUT"), ("wah", "WAH"), ("output", "OUTPUT")):
        panel(text, *PANEL_X[key], b1_lo, b1_hi)
    panel("AUTO", *PANEL_X["auto"], b2_lo, b2_hi)

    # INPUT: what is plugged in, how hard it hits the circuit
    xi = at("input", 0.5)
    three_way("toggle_source", "SOURCE", xi, ROWS[0], ("BUF", "SC", "HB"))
    cont_knob("knob_input", "DRIVE", xi, ROWS[1], "0", "+36")

    # WAH: which circuit, how the pedal sweeps it, its resonance and where the sweep sits
    xb, xc = at("wah", 0.25), at("wah", 0.74)
    step_knob("knob_model", "MODEL", xb, ROWS[0], MODEL_STEPS, MODEL_RANGE)
    step_knob("knob_response", "RESPONSE", xc, ROWS[0], RESPONSE_STEPS, RESPONSE_RANGE,
              ("ORIG", "EVEN", "LIN", "HEEL", "TOE"))   # order of wah::Response
    cont_knob("knob_q", "Q", xb, ROWS[1], "LO", "HI", angle=0)
    cont_knob("knob_range", "RANGE", xc, ROWS[1], "-12", "+12", angle=0)

    # OUTPUT: level, and how much the boost footswitch adds
    xo = at("output", 0.5)
    cont_knob("knob_output", "LEVEL", xo, ROWS[0], "-36", "+12", angle=0)
    cont_knob("knob_boost", "BOOST", xo, ROWS[1], "0", "+12")

    # AUTO: an envelope follower or LFO moves the pedal; main controls on top, timing below
    xs = [at("auto", f) for f in (1 / 6, 3 / 6, 5 / 6)]
    three_way("toggle_auto", "MODE", xs[0], ROWS[2], ("OFF", "ENV", "LFO"))
    cont_knob("knob_sens", "SENS", xs[1], ROWS[2], "0", "10", angle=0)
    cont_knob("knob_depth", "DEPTH", xs[2], ROWS[2], "DN", "UP", angle=0)
    cont_knob("knob_attack", "ATTACK", xs[0], ROWS[3], "1", "200")
    cont_knob("knob_release", "RELEASE", xs[1], ROWS[3], "20", "2k")
    cont_knob("knob_rate", "RATE", xs[2], ROWS[3], "0.1", "10")

    # footswitches: wah on/off on the left, boost on the right, an LED above each
    for name, text, x in (("wah", "WAH ON/OFF", xs[0]), ("boost", "BOOST", xs[2])):
        footswitch("footswitch_" + name, x, ROW_FOOT, z)
        indicator("led_" + name, x, ROW_FOOT + 15 * mm, z, M)
        label(text, x, ROW_FOOT - 15 * mm, z, TITLE, paint)

    # display window (JUCE draws on the glass)
    bez = rounded_box("display_bezel", DISPLAY_W, DISPLAY_H, 1.6 * mm, 4 * mm, 0.6 * mm)
    bez.location = (DISPLAY_X, DISPLAY_Y, z)
    assign(bez, M["chrome"])
    inner = rounded_box("display_inner", DISPLAY_W - 3 * mm, DISPLAY_H - 3 * mm, 1.7 * mm, 3 * mm, 0.3 * mm)
    inner.location = (DISPLAY_X, DISPLAY_Y, z)   # thin black lip between the chrome and the glass
    assign(inner, M["knob"])
    glass = rounded_box("display_glass", DISPLAY_W - 6 * mm, DISPLAY_H - 6 * mm, 1.8 * mm, 2.5 * mm, 0.3 * mm)
    glass.location = (DISPLAY_X, DISPLAY_Y, z)
    assign(glass, M["glass"])


def half_width(y):
    return W_HEEL / 2 + (W_TOE - W_HEEL) / 2 * (y / L)


WALL_T = 3.5 * mm


def side_wall(sx):
    """Wall profile in YZ, extruded WALL_T inward from the base edge."""
    y0, y1, n = PIVOT_Y - RK_BACK - 4 * mm, L - 6 * mm, 48
    h_min, h_max = 0.6 * mm, AXLE_Z + 5 * mm - base_top(PIVOT_Y)

    def h(y):
        d = abs(y - PIVOT_Y)
        if d < 15 * mm:
            return h_max
        if d > 80 * mm:
            return h_min
        t = (d - 15 * mm) / (65 * mm)
        return h_min + (h_max - h_min) * 0.5 * (1 + math.cos(math.pi * t))

    ys = [y0 + (y1 - y0) * i / (n - 1) for i in range(n)]
    bm = bmesh.new()
    top = [bm.verts.new((0, y, base_top(y) + h(y))) for y in ys]
    bot = [bm.verts.new((0, y, base_top(y) - 2 * mm)) for y in reversed(ys)]
    face = bm.faces.new(top + bot)
    ext = bmesh.ops.extrude_face_region(bm, geom=[face])
    for v in [e for e in ext["geom"] if isinstance(e, bmesh.types.BMVert)]:
        v.co.x = -WALL_T
    for v in bm.verts:   # outer face at the base edge, then mirror for the left side
        v.co.x = sx * (half_width(v.co.y) - 1 * mm + v.co.x)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = mesh_obj("side_wall", bm)
    bev = ob.modifiers.new("edges", "BEVEL")
    bev.width = 1.2 * mm
    bev.segments = 3
    bev.limit_method = "ANGLE"
    bev.angle_limit = math.radians(40)
    bev.harden_normals = True
    return ob


def set_pedal(pivot, p):
    """p = 0 heel down .. 1 toe down"""
    pivot.rotation_euler = (math.radians(ANGLE_HEEL + (ANGLE_TOE - ANGLE_HEEL) * p), 0, 0)


# ---------------------------------------------------------------- stage
def use_gpu():
    """OptiX (or CUDA) on the NVIDIA card when available, else CPU."""
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = kind
            prefs.get_devices()
            devs = [d for d in prefs.devices if d.type == kind]
            if devs:
                for d in prefs.devices:
                    d.use = d.type == kind
                return "GPU"
        except TypeError:
            continue
    return "CPU"



def stage(transparent=False):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = use_gpu()
    sc.cycles.samples = 96
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "AgX"
    sc.render.film_transparent = transparent

    # world: Blender's studio HDRI. Strong in reflections (the chrome mirrors the studio's
    # softboxes), weak for diffuse light so the key softbox does the shaping.
    w = bpy.data.worlds.new("studio")
    sc.world = w
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(os.path.join(bpy.utils.resource_path("LOCAL"), "datafiles", "studiolights", "world", HDRI))
    tcw = nt.nodes.new("ShaderNodeTexCoord")
    mpw = nt.nodes.new("ShaderNodeMapping")
    mpw.inputs["Rotation"].default_value = (0, 0, math.radians(WORLD_ROT))
    nt.links.new(tcw.outputs["Generated"], mpw.inputs["Vector"])
    nt.links.new(mpw.outputs["Vector"], env.inputs["Vector"])
    desat = nt.nodes.new("ShaderNodeHueSaturation")
    desat.inputs["Saturation"].default_value = 0.0
    nt.links.new(env.outputs["Color"], desat.inputs["Color"])
    bg_soft = nt.nodes["Background"]
    bg_soft.inputs["Strength"].default_value = 0.39
    bg_refl = nt.nodes.new("ShaderNodeBackground")
    bg_refl.inputs["Strength"].default_value = REFLECT_STRENGTH
    nt.links.new(desat.outputs["Color"], bg_soft.inputs["Color"])
    nt.links.new(desat.outputs["Color"], bg_refl.inputs["Color"])
    lp = nt.nodes.new("ShaderNodeLightPath")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(lp.outputs["Is Glossy Ray"], mix.inputs[0])
    nt.links.new(bg_soft.outputs[0], mix.inputs[1])
    nt.links.new(bg_refl.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], nt.nodes["World Output"].inputs["Surface"])

    floor_mat = mat_floor()
    bpy.ops.mesh.primitive_plane_add(size=4, location=(0, L / 2, 0))
    floor = bpy.context.object
    floor.name = "floor"
    assign(floor, floor_mat)
    if transparent:
        floor.is_shadow_catcher = True

    target = Vector((0, L / 2, 0.035))

    # overhead softbox seen only in reflections: looking straight down, the flat chrome
    # top mirrors whatever is above the camera. Radial falloff gives a natural gradient.
    bpy.ops.mesh.primitive_plane_add(size=1.0, location=(0.10, L / 2 + 0.21, 0.9))
    card = bpy.context.object
    card.name = "overhead_softbox"
    card.scale = (0.45, 0.60, 1.0)
    card.rotation_euler = (math.pi, 0, 0)
    card.visible_camera = card.visible_diffuse = card.visible_shadow = False
    cm = bpy.data.materials.new("softbox")
    nt = cm.node_tree
    nt.nodes.remove(nt.nodes["Principled BSDF"])
    em = nt.nodes.new("ShaderNodeEmission")
    grad = nt.nodes.new("ShaderNodeTexGradient")
    grad.gradient_type = "SPHERICAL"
    tcc = nt.nodes.new("ShaderNodeTexCoord")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.105, 0.115, 0.14, 1)
    ramp.color_ramp.elements[1].position = 0.8
    ramp.color_ramp.elements[1].color = (SOFTBOX, SOFTBOX, SOFTBOX, 1)
    nt.links.new(tcc.outputs["Object"], grad.inputs["Vector"])
    nt.links.new(grad.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    nt.links.new(em.outputs["Emission"], nt.nodes["Material Output"].inputs["Surface"])
    assign(card, cm)

    def area(name, loc, size, power, cam_visible=True):
        d = bpy.data.lights.new(name, "AREA")
        d.size = size
        d.energy = power
        ob = bpy.data.objects.new(name, d)
        bpy.context.collection.objects.link(ob)
        ob.location = loc
        ob.rotation_euler = (target - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        ob.visible_camera = cam_visible
        ob.visible_glossy = False      # chrome reflects only the room, not the softbox

        return d

    area("window", (-0.48, 0.37, 0.39), 0.24, 7, False).color = (1, 0.75, 0.51)
    rim = area("strip", (0.25, 0.29, 0.23), 0.065, 2.5, False)
    rim.shape, rim.size_y = "RECTANGLE", 0.35
    rim.color = (0.44, 0.69, 1)
    area("bounce", (-0.12, -0.25, 0.43), 0.42, 1.55, False).color = (0.88, 0.91, 1)
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.render.filter_size = 1.0
    return target


def camera(target, kind):
    cam_d = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", cam_d)
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    sc = bpy.context.scene
    if kind == "player":   # guitarist standing over the pedal, nearly straight down
        el = math.radians(87)
        d = 1.6
        cam.location = target + Vector((0, -math.cos(el), math.sin(el))) * d
        cam_d.lens = 200
        sc.render.resolution_x, sc.render.resolution_y = 600, 800
    elif kind == "ui":     # the whole side-wing casting, nearly straight down
        el = math.radians(87)
        cam.location = target + Vector((0, -math.cos(el), math.sin(el))) * UI_CAM_DIST
        cam_d.lens = 200
        cam_d.type = "ORTHO"
        cam_d.ortho_scale = UI_CAM_DIST * 36 / 200
        cam_d.sensor_fit = "VERTICAL"     # framing follows the height; width just adds floor
        cam_d.sensor_height = 36
        sc.render.resolution_x, sc.render.resolution_y = 1580, 1060
    else:  # side, from +X, toe to the right
        cam.location = target + Vector((1.5, 0, 0.0))
        cam_d.type = "ORTHO"
        cam_d.ortho_scale = 0.3
        sc.render.resolution_x, sc.render.resolution_y = 1440, 560
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    return cam


def render(path):
    sc = bpy.context.scene
    sc.render.filepath = path
    sc.render.image_settings.file_format = "PNG"
    bpy.ops.render.render(write_still=True)


def contact_sheet(paths, out):
    import numpy as np

    imgs = []
    for p in paths:
        im = bpy.data.images.load(p)
        w, h = im.size
        imgs.append(np.array(im.pixels[:], dtype=np.float32).reshape(h, w, 4))
    top = np.concatenate(imgs[:3], axis=1)            # blender pixels are bottom-up
    side = imgs[3]
    W = max(top.shape[1], side.shape[1])

    def pad(a):
        return np.pad(a, ((0, 0), (0, W - a.shape[1]), (0, 0)), constant_values=1.0)

    sheet = np.concatenate([pad(side), pad(top)], axis=0)  # side at the bottom
    h, w = sheet.shape[:2]
    img = bpy.data.images.new("sheet", w, h)
    img.pixels = sheet.ravel()
    img.filepath_raw = out
    img.file_format = "PNG"
    img.save()


def compare(render_path, out):
    """Reference and render side by side, same size."""
    import numpy as np

    r = bpy.data.images.load(render_path)
    w, h = r.size
    ref = bpy.data.images.load(os.path.join(HERE, "ref_target.png"))
    ref.scale(w, h)
    a = np.array(ref.pixels[:], dtype=np.float32).reshape(h, w, 4)
    b = np.array(r.pixels[:], dtype=np.float32).reshape(h, w, 4)
    sheet = np.concatenate([a, b], axis=1)
    img = bpy.data.images.new("compare", 2 * w, h)
    img.pixels = sheet.ravel()
    img.filepath_raw = out
    img.file_format = "PNG"
    img.save()


# ---------------------------------------------------------------- final layers
UI_CAM_DIST = 2.02         # metres: the deck fills ~82 % of the window height
FINAL_SCALE = 3840 / 1580  # ~2.43x the UI preview: 3840 x 2576 px
PEDAL_FRAMES = 64
DEV_FRAMES = 16           # pedal / big knob frames in wire and clay dev art
KNOB_FRAMES = 64           # every continuous knob, -135 .. +135 deg
KNOBS_CONTINUOUS = ("knob_input", "knob_output", "knob_boost", "knob_q", "knob_range", "knob_sens",
                    "knob_depth", "knob_attack", "knob_release", "knob_rate")
KNOB_RANGE = 135
MODEL_STEPS = 6             # one per wah model, -120 .. +120 deg
MODEL_RANGE = 120
RESPONSE_STEPS = 5         # one per pedal response (wah::Response), -120 .. +120 deg
RESPONSE_RANGE = 120
TOGGLE_TILT = 30          # deg each side for the Source toggle
FEATHER = round(10 * FINAL_SCALE / 1.5)  # keep the soft edge proportional to the art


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
    ramp = lambda n: np.clip(np.minimum(np.arange(n), np.arange(n)[::-1]) / FEATHER, 0, 1)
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
    for ob in [o for o in bpy.data.objects if o.name.startswith(("flute_cut", "Sphere", "recess_cutter"))]:
        bpy.data.objects.remove(ob)


def crop_patch(full, rect, path):
    """Cut rect (x, y, w, h; top-left origin) out of a full-frame pixel array and save it feathered."""
    import numpy as np

    H = full.shape[0]
    x, y, w, h = rect
    a = full[H - y - h:H - y, x:x + w].copy()          # Blender pixel rows run bottom-up
    ramp = lambda n: np.clip(np.minimum(np.arange(n), np.arange(n)[::-1]) / FEATHER, 0, 1)
    a[:, :, 3] *= np.outer(ramp(h), ramp(w))
    im = bpy.data.images.new("patch", w, h, alpha=True)
    im.pixels = a.ravel()
    im.filepath_raw = path
    im.file_format = "PNG"
    im.save()
    bpy.data.images.remove(im)


def stage_reflections():
    """Reflection-only stage rig for the second rocker pass."""
    import numpy as np

    s = bpy.context.scene
    bpy.data.objects["overhead_softbox"].hide_render = True
    nt = s.world.node_tree
    bg = next(n for n in nt.nodes if n.type == "BACKGROUND" and n.name != "Background")
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    w, h = 1536, 768
    v, u = np.mgrid[0:h, 0:w]
    a = (0.5 - u / w) * 2 * np.pi
    b = (v / h - 0.5) * np.pi
    x = np.cos(a) * np.cos(b)
    y = np.sin(a) * np.cos(b)
    z = np.sin(b)
    im = np.ones((h, w, 4), dtype="f")
    rgb = im[:, :, :3]
    rgb[:] = (0.09 + 0.12 * np.cos(23 * a) ** 4 + 0.13 * (z < 0))[:, :, None] * [0.75, 0.8, 1]
    X = x / np.maximum(z, 0.001)
    Y = y / np.maximum(z, 0.001)
    U = X * 0.89 + Y * 0.456
    V = Y * 0.89 - X * 0.456
    for row in [-1.25, -0.39, 0.015, 1.05]:
        d = V - row
        mask = ((abs(abs(d) - 0.065) < 0.009) | (abs(d - 0.065 * np.sin(U * 32)) < 0.009)) & (z > 0)
        rgb[mask] = [0.48, 0.5, 0.56]
        for i in range(-4, 5):
            p = i * 0.19 + 0.02
            r = ((U - p) ** 2 + (d - 0.045) ** 2) / (0.0012 * (1 + p * p + row * row))
            c = np.array([0.32, 0.56, 1] if (i + int(row * 5)) % 4 < 2 else [1, 0.62, 0.32])
            rgb[r < 1.6] = 0.025
            rgb += ((9 * np.exp(-r * 2) + 0.6 * np.exp(-r * 0.12)) * (z > 0))[:, :, None] * c
    env.image = bpy.data.images.new("Stage", width=w, height=h, float_buffer=True)
    env.image.pixels.foreach_set(im.ravel())
    env.image.update()
    nt.links.new(env.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 1.3
    for m in bpy.data.materials:
        if m.name.startswith("chrome."):
            for n in m.node_tree.nodes:
                if n.type == "BSDF_PRINCIPLED":
                    t = n.inputs["Roughness"]
                    for link in list(t.links):
                        m.node_tree.links.remove(link)
                    t.default_value = 0.105


def blend_reflections(path, second):
    """Match the 90/10 preview blend in display space."""
    import numpy as np

    studio, stage = [bpy.data.images.load(file) for file in (path, second)]
    assert studio.size[:] == stage.size[:]
    for im in (studio, stage):
        im.colorspace_settings.name = "Non-Color"
    data = np.empty(len(studio.pixels), dtype=np.float32)
    other = np.empty_like(data)
    studio.pixels.foreach_get(data)
    stage.pixels.foreach_get(other)
    studio.pixels.foreach_set(0.9 * data + 0.1 * other)
    studio.save()
    for im in (studio, stage):
        bpy.data.images.remove(im)
    os.remove(second)


def final(samples, look="cycles"):
    """The editor art in out/final: background, one patch per animated control and frame, and
    manifest.json. look: cycles (the real art), or wire / clay (Workbench dev art: fewer frames,
    and every frame is one full render that all patches are cropped from; about half a minute)."""
    import json
    import numpy as np

    dev = look != "cycles"
    clear_scene()
    pivot = build()
    stage()
    camera(Vector((DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 0.03)), "ui")
    bake_modifiers()
    sc = bpy.context.scene
    sc.render.resolution_x = round(sc.render.resolution_x * FINAL_SCALE)
    sc.render.resolution_y = round(sc.render.resolution_y * FINAL_SCALE)
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    sc.render.image_settings.color_mode = "RGBA"
    sc.cycles.samples = samples
    sc.render.use_persistent_data = not dev
    sc.cycles.adaptive_threshold = 0.03
    if dev:
        workbench(look == "clay")
        sc.display.render_aa = "FXAA"
    d = os.path.join(OUT, "final")
    os.makedirs(d, exist_ok=True)
    cam_dist = (sc.camera.location - Vector((DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 0.03))).length
    px_per_mm = sc.render.resolution_y / (36 / 200 * cam_dist * 1000)   # at deck height
    man = {"size": [sc.render.resolution_x, sc.render.resolution_y], "layers": {}}
    sweep_frames = DEV_FRAMES if dev else None

    # Every animated layer: its patch rect, frame count and a function posing frame i.
    layers = []

    # rocker: patch covers the rocker at both extremes plus its shadow
    rocker_objs = [o for o in pivot.children if not o.hide_render]
    pts = []
    for p in (0.0, 1.0):
        set_pedal(pivot, p)
        bpy.context.view_layer.update()
        pts += world_corners(rocker_objs)
    n = sweep_frames or PEDAL_FRAMES
    layers.append(("pedal", pixel_rect(pts, 14 * px_per_mm), n, lambda i, n=n: set_pedal(pivot, i / (n - 1)),
                   {"param": "pedal", "note": "frame 0 = heel down, last = toe down"}))

    # knobs: patch covers the knob plus its shadow (the printed scale around it doesn't move)
    def knob_layer(name, frames, a0, a1):
        root = bpy.data.objects[name]
        x, y, z = root.location
        reach = KNOB_R + 4 * mm
        rect = pixel_rect([(x - reach, y - reach, z), (x + reach, y + reach, z), (x, y, z + 24 * mm)],
                          8 * px_per_mm)
        pose = lambda i: setattr(root, "rotation_euler", (0, 0, -math.radians(a0 + (a1 - a0) * i / (frames - 1))))
        layers.append((name, rect, frames, pose, {"angle": [a0, a1]}))

    for name in KNOBS_CONTINUOUS:
        knob_layer(name, sweep_frames or KNOB_FRAMES, -KNOB_RANGE, KNOB_RANGE)
    knob_layer("knob_model", MODEL_STEPS, -MODEL_RANGE, MODEL_RANGE)
    knob_layer("knob_response", RESPONSE_STEPS, -RESPONSE_RANGE, RESPONSE_RANGE)

    # 3-way toggles: up / centre / down, with the matching LED lit
    def toggle_layer(name, note):
        bat = bpy.data.objects[name]
        leds = [bpy.data.objects[f"led_{name}_{i}"] for i in range(3)]
        x, y, z = bat.location
        r = 15 * mm

        def pose(i):
            set_toggle(bat, i - 1)
            for k, led in enumerate(leds):
                set_lit(led, k == i)

        layers.append((name, pixel_rect([(x - r, y - r, z), (x + 19 * mm, y + r, z + 12 * mm)], 5 * px_per_mm),
                       3, pose, {"note": note}))
        return pose

    toggles = [toggle_layer("toggle_source", "BUF / SC / HB"), toggle_layer("toggle_auto", "OFF / ENV / LFO")]

    # Each travel step has an unlit and lit frame. Only the plunger moves.
    def switch_layer(name):
        led = bpy.data.objects["led_" + name]
        x, y, z = bpy.data.objects["footswitch_" + name].location
        plunger = bpy.data.objects["footswitch_" + name]

        def pose(i):
            set_lit(led, bool(i % 2))
            plunger.delta_location.z = -0.95 * mm * (i // 2)

        layers.append(("footswitch_" + name, pixel_rect([(x - 11 * mm, y - 11 * mm, z - 8 * mm),
                                                         (x + 11 * mm, y + 19 * mm, z + 6 * mm)], 5 * px_per_mm),
                       10, pose, {"note": "five travel steps, off / on at each step"}))
        return pose

    switches = [switch_layer("wah"), switch_layer("boost")]
    built_angle = {l[0]: bpy.data.objects[l[0]].rotation_euler.copy()
                   for l in layers if l[0].startswith("knob_")}

    def rest():   # the background pose: rocker at mid, knobs as built, toggles centred, switches off
        set_pedal(pivot, 0.5)
        for name, rot in built_angle.items():
            bpy.data.objects[name].rotation_euler = rot
        for pose in toggles:
            pose(1)
        for pose in switches:
            pose(0)

    rest()
    sc.render.use_border = False
    render(os.path.join(d, "background.png"))
    for name, rect, frames, pose, extra in layers:
        os.makedirs(os.path.join(d, name), exist_ok=True)
        man["layers"][name] = {"rect": rect, "frames": frames, **extra}

    if dev:   # one full render per frame, every layer posed at once; the patches don't overlap
        full_path = os.path.join(d, "_full.png")
        for i in range(max(l[2] for l in layers)):
            for name, rect, frames, pose, extra in layers:
                pose(min(i, frames - 1))
            render(full_path)
            im = bpy.data.images.load(full_path)
            full = np.array(im.pixels[:], dtype=np.float32).reshape(im.size[1], im.size[0], 4)
            bpy.data.images.remove(im)
            for name, rect, frames, pose, extra in layers:
                if i < frames:
                    crop_patch(full, rect, os.path.join(d, name, f"{i:03d}.png"))
        os.remove(full_path)
    else:     # each patch rendered on its own, only its border region
        original_camera = sc.camera.matrix_world.copy()
        for name, rect, frames, pose, extra in layers:
            # A true overhead projection keeps the knob index straight over its skirt.
            sc.camera.matrix_world = original_camera.copy()
            if name.startswith("knob_"):
                sc.camera.location = (DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 2.05)
                sc.camera.rotation_euler = (0, 0, 0)
            for i in range(frames):
                pose(i)
                render_patch(rect, os.path.join(d, name, f"{i:03d}.png"))
            rest()

        # Only the rocker needs a second reflection pass.
        stage_reflections()
        name, rect, frames, pose, _ = layers[0]
        second = os.path.join(d, "stage.png")
        sc.cycles.samples = max(4, samples // 2)
        for i in range(frames):
            pose(i)
            render_patch(rect, second)
            blend_reflections(os.path.join(d, name, f"{i:03d}.png"), second)

    # display glass and LED positions, for the editor to draw on
    for name, obj, half in (("display", "display_glass", ((DISPLAY_W - 6 * mm) / 2, (DISPLAY_H - 6 * mm) / 2)),):
        o = bpy.data.objects[obj]
        x, y, z = o.location
        man["layers"][name] = {"rect": pixel_rect([(x - half[0], y - half[1], z), (x + half[0], y + half[1], z)], 0)}

    with open(os.path.join(d, "manifest.json"), "w") as f:
        json.dump(man, f, indent=2)


def open_scene(p):
    """Build the UI scene in the open Blender window. Runs from a timer once the window exists:
    a startup script has no window context, and factory-resetting from the UI would close it."""
    win = bpy.context.window_manager.windows[0]
    area = next(a for a in win.screen.areas if a.type == "VIEW_3D")
    region = next(r for r in area.regions if r.type == "WINDOW")
    with bpy.context.temp_override(window=win, area=area, region=region):
        for coll in (bpy.data.objects, bpy.data.meshes, bpy.data.curves, bpy.data.materials,
                     bpy.data.lights, bpy.data.cameras, bpy.data.worlds):
            for block in list(coll):
                coll.remove(block)
        pivot = build()
        set_pedal(pivot, p)
        stage()
        camera(Vector((DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 0.03)), "ui")
        area.spaces.active.region_3d.view_perspective = "CAMERA"
    if "--quit" in sys.argv:   # smoke test
        print("SCENE OK", len(bpy.data.objects), "objects")
        bpy.ops.wm.quit_blender()
    return None


def wire(p, solid=False):
    """The UI camera view drawn by Workbench instead of Cycles: same geometry and framing as
    the final art, in about a second, for checking layout. out/wire.png"""
    clear_scene()
    pivot = build()
    set_pedal(pivot, p)
    camera(Vector((DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 0.03)), "ui")
    workbench(solid)
    render(os.path.join(OUT, "wire.png"))


def greybox_tone(ob):
    """Flat grey for the dev look: the brightness of the object's base colour, spread out."""
    mat = ob.active_material
    if mat is None or not mat.use_nodes:
        return 0.5
    if mat.name.startswith("led"):
        return 0.95
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf is None or bsdf.inputs["Base Color"].is_linked:   # textured: casting, chrome, rubber
        return {"base_wrinkle": 0.22, "chrome": 0.78, "rubber": 0.12, "floor": 0.55}.get(mat.name, 0.5)
    r, g, b, _ = bsdf.inputs["Base Color"].default_value
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    return 0.3 + 0.65 * min(1.0, lum ** 0.5)


def workbench(solid):
    """Switch the scene to Workbench, which renders in seconds instead of minutes: clay
    (grey solids, cavity shading, outlines) or wire (near-white flat solids with dark outlines:
    reads like a line drawing; Workbench draws no real wireframe in a background render)."""
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.view_settings.view_transform = "Standard"   # AgX (for Cycles) washes these out
    sh = sc.display.shading
    sh.type = "SOLID"
    sh.color_type = "SINGLE"
    sh.show_object_outline = True
    sh.object_outline_color = (0.05, 0.05, 0.06)
    if solid:
        sh.light = "STUDIO"
        sh.single_color = (0.55, 0.55, 0.57)
        sh.show_cavity = True
    else:
        # greybox: each object a flat grey from its material's brightness (dark deck and knobs,
        # light print and chrome), outlined, so every control reads at the editor's size
        sh.light = "FLAT"
        sh.color_type = "OBJECT"
        sh.show_cavity = True
        sh.cavity_type = "SCREEN"
        sh.curvature_ridge_factor, sh.curvature_valley_factor = 0.6, 1.5
        for ob in bpy.data.objects:
            ob.color = (*([greybox_tone(ob)] * 3), 1.0)
    sc.display.render_aa = "8"
    if "overhead_softbox" in bpy.data.objects:   # reflection-only card above the pedal
        bpy.data.objects["overhead_softbox"].hide_render = True
    w = bpy.data.worlds.new("workbench")
    w.color = (0.8, 0.8, 0.78) if not solid else (0.35, 0.35, 0.37)
    sc.world = w


def main():
    args =sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["preview"]
    os.makedirs(OUT, exist_ok=True)
    if args[0] == "frames":   # frames N [samples]: heel -> toe sweep for the browser viewer
        n = int(args[1]) if len(args) > 1 else 32
        clear_scene()
        pivot = build()
        camera(stage(), "player")
        if len(args) > 2:
            bpy.context.scene.cycles.samples = int(args[2])
        d = os.path.join(OUT, "frames")
        os.makedirs(d, exist_ok=True)
        for i in range(n):
            set_pedal(pivot, i / (n - 1))
            render(os.path.join(d, f"{i:03d}.png"))
        return
    if args[0] == "final":    # final [samples]: background + every animated layer
        if len(args) > 1 and args[1] in ("wire", "clay"):   # final wire|clay: dev art in about a minute
            final(0, args[1])
        else:
            final(int(args[1]) if len(args) > 1 else 128)
        return
    if args[0] == "scene":    # scene [pedal]: build the UI scene and leave it open (run without -b)
        bpy.app.timers.register(lambda: open_scene(float(args[1]) if len(args) > 1 else 0.5), first_interval=0.5)
        return
    if args[0] == "wire":     # wire [pedal] [solid]: fast layout check, Workbench wireframe (seconds)
        wire(float(args[1]) if len(args) > 1 else 0.5, len(args) > 2 and args[2] == "solid")
        return
    if args[0] == "ui":       # ui [pedal] [samples]: one still of the whole casting
        clear_scene()
        pivot = build()
        set_pedal(pivot, float(args[1]) if len(args) > 1 else 0.5)
        target = stage()
        camera(Vector((DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 0.03)), "ui")
        if len(args) > 2:
            bpy.context.scene.cycles.samples = int(args[2])
        render(os.path.join(OUT, "ui.png"))
        return
    if args[0] == "preview":
        paths = []
        for i, p in enumerate((0.0, 0.5, 1.0)):
            clear_scene()
            pivot = build()
            set_pedal(pivot, p)
            camera(stage(), "player")
            paths.append(os.path.join(OUT, f"preview_{i}.png"))
            render(paths[-1])
        clear_scene()
        pivot = build()
        set_pedal(pivot, 0.5)
        camera(stage(), "side")
        paths.append(os.path.join(OUT, "preview_side.png"))
        render(paths[-1])
        contact_sheet(paths, os.path.join(OUT, "preview_sheet.png"))
        compare(paths[1], os.path.join(OUT, "compare.png"))


main()
