"""Standalone static study. Run blender -b -P assets/pedal/studio.py -- 48 150
Arguments are Cycles samples and resolution percentage. Outputs in out/studio/.
Units are metres. Y runs heel (0) -> toe (+L), Z is up, X is the pedal's right side.
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out", "studio")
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
BAND_Y = ((157 * mm, 272 * mm), (36 * mm, 152 * mm))   # (bottom, top) of the two panel bands
ROWS = (235 * mm, 186 * mm, 114 * mm, 64 * mm)         # knob rows: two per band, ~50 mm apart
PANEL_TITLE_DY = 7.5 * mm                              # panel names: this far below the panel's top
ROW_FOOT = 8 * mm                                      # footswitch row
KNOB_R = 12 * mm          # flange radius of every knob
PEDAL_Y = -30 * mm        # rocker moved toward the heel edge, so the display fits above its toe
DISPLAY_W, DISPLAY_H = RK_W_TOE, 48 * mm   # bezel, as wide as the rocker's toe; glass 6 mm smaller
                                           # (ends MARGIN above the rocker's toe)
DISPLAY_Y = BAND_Y[0][1] - DISPLAY_H / 2   # chrome bezel top flush with the panels' top
DISPLAY_X = PEDAL_X + 2.5 * mm   # the rocker's top shows ~2.5 mm right of its base from the camera: centre on that
TOP_X0 = PANEL_X["input"][0] - MARGIN
# right and heel: measured on the render, the rocker's visible edge is ~3 mm inside its toe width
# (it narrows toward the heel) and its heel end shows ~5 mm higher than its rest position
TOP_X1 = PEDAL_X + RK_W_TOE / 2 + MARGIN - 3 * mm
TOP_Y1 = BAND_Y[0][1] + MARGIN
TOP_Y0 = PEDAL_Y + PIVOT_Y - RK_BACK - MARGIN + 5 * mm     # below the rocker's heel end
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
        blend.inputs[0].default_value = wear_percent / 100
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
             plug=mat_plain("plug_metal", (0.7, 0.69, 0.66), 0.3, 1.0),
             cable=mat_plain("cable_rubber", (0.012, 0.012, 0.012), 0.42))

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
    assign(frame, mat_chrome(worn=True) if closeup else M["chrome"])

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
    """Black stepped knob after the reference sheet: a wide flange whose top slopes down from
    the body to a short upright rim, and on it a narrower body with seven U-shaped flutes that
    stop in rounded ends just above the flange. The body top is a shallow dome rolling over a
    rounded rim; a white pointer follows that surface out to the rim.
    r is the flange radius. Returns the empty that rotates it (deg, clockwise positive)."""
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z)
    fl_h = 0.3 * r                      # flange height at the body
    rim_h = 0.35 * fl_h                 # upright part of the flange edge
    rb, bh = 0.74 * r, 0.9 * r          # body radius, body height above the flange
    rr, dome = 0.2 * rb, 0.07 * rb      # body rim radius, dome rise at the centre
    top = fl_h + bh                     # height where the rim meets the dome
    rho0 = rb - rr

    # flange: flat bottom, upright rim, then a slope that rounds over and flattens into the body
    prof = [(0.0, 0.0), (r, 0.0), (r, rim_h)]
    n = 24
    for i in range(1, n + 1):
        t = i / n
        rise = 0.3 * math.sqrt(1 - (1 - t) ** 2) + 0.7 * math.sin(t * math.pi / 2)
        prof.append((r - (r - 0.9 * rb) * t, rim_h + (fl_h - rim_h) * rise))
    prof.append((0.0, fl_h))
    flange = lathe(name + "_flange", prof, steps=160)
    assign(flange, M["knob"])
    bpy.ops.mesh.primitive_torus_add(major_radius=r * 0.982, minor_radius=0.32 * mm,
                                    location=(0, 0, rim_h + 0.65 * mm))
    trim = bpy.context.object
    trim.parent = root
    assign(trim, M["alu"])

    def surf_z(rho):
        """Height of the body's top surface at radius rho (dome, then the rounded rim)."""
        if rho <= rho0:
            return top + dome * (1 - (rho / rho0) ** 2)
        return top - rr + math.sqrt(max(0.0, rr * rr - (rho - rho0) ** 2))

    # body: upright side, rounded rim, shallow dome
    prof = [(0.0, fl_h - 0.3 * mm), (rb, fl_h - 0.3 * mm), (rb, top - rr)]
    for i in range(1, 13):
        a = math.pi / 2 * i / 12
        prof.append((rho0 + rr * math.cos(a), top - rr + rr * math.sin(a)))
    for i in range(1, 13):
        rho = rho0 * (1 - i / 12)
        prof.append((rho, surf_z(rho)))
    body = lathe(name + "_body", prof, steps=192)

    flutes, fr = 7, 0.3 * rb           # flute count and radius
    cutters = []
    for i in range(flutes):
        a = 2 * math.pi * (i + 0.5) / flutes      # a lobe, not a flute, at 12 o'clock
        cx, cy = 1.08 * rb * math.sin(a), 1.08 * rb * math.cos(a)
        z0 = fl_h + 0.22 * bh                     # round end of the flute
        z1 = top + dome + 2 * mm
        c = cylinder("flute_cut", fr, z1 - z0, (cx, cy, (z0 + z1) / 2), verts=64)
        bpy.ops.mesh.primitive_uv_sphere_add(radius=fr, location=(cx, cy, z0), segments=64, ring_count=32)
        cutters += [c, bpy.context.object]
    for c in cutters:
        m = body.modifiers.new("flute", "BOOLEAN")
        m.operation, m.object, m.solver = "DIFFERENCE", c, "EXACT"
        c.hide_render = True
        c.hide_set(True)
        c.parent = root
    b = body.modifiers.new("b", "BEVEL")
    b.width, b.segments, b.limit_method = 0.45 * mm, 3, "ANGLE"   # soften the flute edges
    b.angle_limit = math.radians(35)
    b.harden_normals = True
    assign(body, M["knob"])

    # pointer: a thin painted strip lying on the dome and over the rim
    bm = bmesh.new()
    w, steps = 0.55 * mm, 28
    rows = []
    for i in range(steps + 1):
        rho = 0.3 * rb + (rb - 0.3 * rr - 0.3 * rb) * i / steps
        zs = surf_z(rho)
        rows.append([bm.verts.new((sx * w, rho, zs + dz)) for sx, dz in
                     ((-1, 0.05 * mm), (1, 0.05 * mm), (1, -0.3 * mm), (-1, -0.3 * mm))])
    for a_, b_ in zip(rows, rows[1:]):
        for k in range(4):
            bm.faces.new((a_[k], a_[(k + 1) % 4], b_[(k + 1) % 4], b_[k]))
    bm.faces.new(rows[0][::-1])
    bm.faces.new(rows[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ptr = mesh_obj(name + "_pointer", bm)
    assign(ptr, M["paint"])
    for p in (flange, body, ptr):
        p.parent = root
    root.rotation_euler = (0, 0, -math.radians(angle))
    return root


def toggle(x, y, z, pos, M, name="toggle_source"):
    """Mini 3-way toggle lying along the column: hex nut, bushing and a chrome bat.
    pos -1 / 0 / +1 = up (toe, BUF) / centre (SC) / down (heel, HB)."""
    nut = cylinder("toggle_nut", 6.5 * mm, 2.4 * mm, (x, y, z + 1.2 * mm), verts=6)
    nut.rotation_euler = (0, 0, math.radians(30))
    bevel = nut.modifiers.new("chamfer", "BEVEL")
    bevel.width, bevel.segments = 0.52 * mm, 3
    assign(nut, M["nickel"])
    washer = cylinder("washer", 7.6 * mm, 0.72 * mm, (x, y, z + 0.36 * mm), verts=96)
    assign(washer, M["alu"])
    bush = cylinder("toggle_bushing", 3.2 * mm, 3 * mm, (x, y, z + 3.5 * mm), verts=32)
    assign(bush, M["nickel"])
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z + 5 * mm)
    bat = cylinder("bat", 1.5 * mm, 13 * mm, (0, 0, 6.5 * mm), verts=24)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=2.2 * mm, location=(0, 0, 13 * mm))
    tip = bpy.context.object
    bpy.ops.object.shade_smooth()
    for p in (bat, tip):
        assign(p, M["chrome"])
        p.parent = root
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
    along_x("plug_collar", 5.0 * mm, 4 * mm, x, M["nickel"])
    along_x("plug_barrel", 6.3 * mm, 34 * mm, x + 4 * mm, M["plug"], bevel=1.4 * mm)
    along_x("plug_grip", 6.5 * mm, 12 * mm, x + 14 * mm, M["plug"], verts=24)   # faceted grip band
    bpy.ops.mesh.primitive_cone_add(radius1=5.4 * mm, radius2=3.9 * mm, depth=24 * mm,
                                    location=(sx * (x + 38 * mm + 12 * mm), jy, jz),
                                    rotation=(0, sx * math.pi / 2, 0), vertices=48)
    boot = bpy.context.object
    bpy.ops.object.shade_smooth()
    assign(boot, M["cable"])
    # cable: leaves the boot straight, sags under its own weight onto the floor a few cm out,
    # then curves gently toward the toe (the amp) and leaves the frame; slightly different on
    # each side so the pair doesn't look mirrored
    x0 = x + 62 * mm
    cr = 3.6 * mm                                   # cable radius: resting on the floor at z = cr
    out = 52 * mm if sx < 0 else 60 * mm            # where it lands
    turn = 1.0 if sx < 0 else 1.15
    pts = [(sx * x0, jy, jz),
           (sx * (x0 + 14 * mm), jy + 0.5 * mm, jz - 3.5 * mm),              # still straight
           (sx * (x0 + 0.62 * out), jy + 6 * mm * turn, cr + 4 * mm),         # sagging
           (sx * (x0 + out), jy + 22 * mm * turn, cr),                        # on the floor
           (sx * (x0 + out + 14 * mm), jy + 60 * mm * turn, cr),
           (sx * (x0 + out + 20 * mm), jy + 130 * mm, cr),
           (sx * (x0 + out + 16 * mm), jy + 320 * mm, cr)]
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
    ob = bpy.data.objects.new("cable", cu)
    bpy.context.collection.objects.link(ob)
    ob.data.materials.append(M["cable"])


def footswitch(name, x, y, z, M):
    """Stomp switch: hex nut, threaded bushing and a chrome push button. Returns the button,
    which moves down a little when pressed."""
    nut = cylinder(name + "_nut", 9 * mm, 2.6 * mm, (x, y, z + 1.3 * mm), verts=6)
    nut.rotation_euler = (0, 0, math.radians(30))
    bevel = nut.modifiers.new("chamfer", "BEVEL")
    bevel.width, bevel.segments = 0.52 * mm, 3
    assign(nut, M["nickel"])
    washer = cylinder("washer", 10.8 * mm, 0.72 * mm, (x, y, z + 0.36 * mm), verts=96)
    assign(washer, M["alu"])
    bush = cylinder(name + "_bushing", 6.5 * mm, 4 * mm, (x, y, z + 4.6 * mm), verts=48)
    assign(bush, M["nickel"])
    btn = cylinder(name, 5.2 * mm, 5 * mm, (x, y, z + 8.5 * mm), verts=48)
    b = btn.modifiers.new("b", "BEVEL")
    b.width, b.segments = 1.2 * mm, 4
    assign(btn, M["chrome"])
    return btn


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
        footswitch("footswitch_" + name, x, ROW_FOOT, z, M)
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
    phosphor = mat_plain("amber display", (0.8, 0.25, 0.02), 0.4)
    shader = Nodes(phosphor).bsdf
    shader.inputs["Emission Color"].default_value = (1, 0.32, 0.04, 1)
    shader.inputs["Emission Strength"].default_value = 2.3
    label("GCB95", DISPLAY_X, DISPLAY_Y, z + 1.9 * mm, 13 * mm, phosphor)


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


UI_CAM_DIST = 2.02
KNOB_RANGE = 135
MODEL_STEPS, MODEL_RANGE = 9, 120
RESPONSE_STEPS, RESPONSE_RANGE = 5, 120
TOGGLE_TILT = 30

args = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
closeup = "wear" in args
# Optional fourth argument for comparing finishes, e.g. -- 32 300 wear 10.
wear_percent = int(args[3]) if closeup and len(args) > 3 else 10
if not 0 <= wear_percent <= 100:
    raise ValueError("Wear percentage must be between 0 and 100")
os.makedirs(OUT, exist_ok=True)
clear_scene()
pivot = build()
set_pedal(pivot, 0.5)
set_lit(bpy.data.objects["led_wah"], True)
stage()
camera(Vector((DECK_CX, (DECK_Y0 + DECK_Y1) / 2, 0.03)), "ui")
scene = bpy.context.scene
scene.cycles.samples = int(args[0]) if args else 48
scene.render.resolution_percentage = int(args[1]) if len(args) > 1 else 150
scene.cycles.adaptive_threshold = 0.025
# Append "wear" to the sample count and scale for a single rocker detail.
stem = f"wear-{wear_percent}-scratches" if closeup else "studio"
if closeup:
    scene.render.use_border = scene.render.use_crop_to_border = True
    scene.render.border_min_x, scene.render.border_max_x = 0.58, 0.875
    scene.render.border_min_y, scene.render.border_max_y = 0.015, 0.78
scene.render.filepath = os.path.join(OUT, stem + ".png")
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, stem + ".blend"), compress=True)
render(scene.render.filepath)
