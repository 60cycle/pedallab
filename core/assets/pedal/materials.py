"""The shader-node helper, and the materials: the casting's crinkle paint, chrome, rubber, the
LEDs, the floor, brushed grain, and plain ones."""
import math
import os

import bpy

from .layout import mm

HERE = os.path.dirname(os.path.abspath(__file__))

FLOOR_BOARDS = 9
FLOOR_BOARD_W = 0.075    # m
FLOOR_VALUE = 0.26
FLOOR_SAT = 0.85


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


def mat_base(colour):
    """Crinkle-painted casting: rubbed and chipped edges, dust in the corners."""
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
    if colour:
        # Tint the crinkle map relative to its mean grey (45/255), in linear RGB.
        def linear(v):
            v /= 255
            return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4

        rgb = bytes.fromhex(colour.lstrip("#"))
        dark.inputs[7].default_value = (*[linear(v) / linear(45) for v in rgb], 1)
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


def mat_chrome(worn_surface_z=None):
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
    if worn_surface_z is not None:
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
    grime = N.math("MULTIPLY", N.cavity(5 * mm), N.remap(N.noise(50.0, 6.0), 0.3, 0.7, 0.5, 1.0))

    col = N.mix(N.math("MULTIPLY", scratches, 0.5), (0.8, 0.82, 0.85, 1), (0.62, 0.63, 0.65, 1))
    col = N.mix(grime, col, (0.06, 0.055, 0.05, 1))
    mul = lambda a, b: N.math("MULTIPLY", a, b)
    add = lambda a, b: N.math("ADD", a, b)
    dull = N.math("MAXIMUM", mul(grime, 0.8), mul(scratches, 0.7))
    rough = N.math("MAXIMUM", add(0.05, mul(scratches, 0.5)), mul(smudge, 0.2))

    def finish(shader, color, tarnish, roughness):
        N.link(color, shader.inputs["Base Color"])
        N.link(N.math("SUBTRACT", 1.0, tarnish), shader.inputs["Metallic"])
        N.link(N.math("MAXIMUM", roughness, mul(grime, 0.8)), shader.inputs["Roughness"])

    if worn_surface_z is not None:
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
            local.inputs["Location"].default_value = (x * mm, y * mm, worn_surface_z)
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
    """Wooden floor boards from tex_floor.jpg (Poly Haven's wood_floor, CC0, turned so the boards
    run across the window; 8192 px square, 9 boards top to bottom), scaled to FLOOR_BOARD_W a board."""
    m = bpy.data.materials.new("floor")
    n = Nodes(m)
    tc = n.new("ShaderNodeTexCoord")
    mp = n.new("ShaderNodeMapping")
    tex = n.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(HERE, "tex_floor.jpg"))
    w, h_px = tex.image.size
    h = FLOOR_BOARDS * FLOOR_BOARD_W           # texture height in metres
    mp.inputs["Scale"].default_value = (1 / (h * w / h_px), 1 / h, 1)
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


def brushed_grain(material, direction, scale, strength, depth):
    nodes = Nodes(material)
    grain = nodes.new("ShaderNodeVectorMath")
    grain.operation = "MULTIPLY"
    grain.inputs[1].default_value = direction
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], grain.inputs[0])
    noise = nodes.new("ShaderNodeTexNoise", Scale=scale, Detail=2.0)
    nodes.link(grain.outputs[0], noise.inputs["Vector"])
    bump = nodes.new("ShaderNodeBump", Strength=strength, Distance=depth)
    nodes.link(noise.outputs["Fac"], bump.inputs["Height"])
    nodes.link(bump.outputs["Normal"], nodes.bsdf.inputs["Normal"])


def mat_plain(name, rgb, rough, metal=0.0):
    m = bpy.data.materials.new(name)
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    return m
