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
    N = Nodes(m)
    N.bsdf.inputs["Specular IOR Level"].default_value = 0.3
    ao = N.new("ShaderNodeAmbientOcclusion", Distance=0.002)    # low in the grooves between ribs
    blotch = N.noise(40.0, 6.0)                                 # uneven dust
    wear = N.noise(7.0, 2.0)                                    # large worn patch where the foot rests

    groove = N.remap(ao.outputs["AO"], 0.35, 1.0, 1.0, 0.0)
    dust = N.math("MULTIPLY", groove, N.remap(blotch, 0.4, 0.75, 0.1, 0.5))
    dust = N.math("ADD", dust, N.remap(blotch, 0.6, 0.85, 0.0, 0.03))  # a light film of dust everywhere

    worn = N.remap(wear, 0.45, 0.65)
    base_col = N.mix(worn, (0.011, 0.012, 0.014, 1), (0.034, 0.032, 0.029, 1))
    N.link(N.mix(dust, base_col, (0.085, 0.08, 0.075, 1)), N.bsdf.inputs["Base Color"])
    rough = N.math("MAXIMUM", N.remap(worn, 0.0, 1.0, 0.68, 0.36), N.remap(dust, 0.0, 1.0, 0.0, 0.95))
    N.link(rough, N.bsdf.inputs["Roughness"])

    bump = N.new("ShaderNodeBump", Strength=0.25, Distance=0.0002)
    N.link(N.noise(900.0, 2.0), bump.inputs["Height"])
    N.link(bump.outputs["Normal"], N.bsdf.inputs["Normal"])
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


def mat_turned_aluminium():
    """A knob's cap: concentric tool marks around the spindle axis. The studio lights determine
    the highlight, even as the mesh turns under them."""
    metal = mat_plain("Turned aluminium", (0.78, 0.77, 0.75), 0.34, 1.0)
    n = Nodes(metal)
    tangent = n.new("ShaderNodeTangent")
    tangent.direction_type = "RADIAL"
    tangent.axis = "Z"
    next(i for i in n.bsdf.inputs if i.name in ("Anisotropic", "Anisotropic IOR Level")).default_value = 0.8
    n.link(tangent.outputs["Tangent"], n.bsdf.inputs["Tangent"])
    rings = n.new("ShaderNodeTexWave", Scale=1500)
    rings.wave_type = "RINGS"
    rings.rings_direction = "Z"
    n.link(n.new("ShaderNodeTexCoord").outputs["Object"], rings.inputs["Vector"])
    bump = n.new("ShaderNodeBump", Strength=0.25, Distance=0.004 * mm)
    n.link(rings.outputs["Fac"], bump.inputs["Height"])
    n.link(bump.outputs["Normal"], n.bsdf.inputs["Normal"])
    return metal


def mat_diamond_grip():
    """A plug's grip: a diamond knurl from two crossed sine ridges."""
    grip = mat_plain("diamond grip", (0.48, 0.46, 0.43), 0.46, 0.68)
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
    return grip


def mat_brushed():
    """A footswitch's face: fine brushed grain."""
    face = mat_plain("Brushed", (0.32, 0.30, 0.27), 0.4, 0.91)
    n = face.node_tree
    noise = n.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 90
    b = n.nodes.new("ShaderNodeBump")
    b.inputs["Distance"].default_value = 0.000027
    n.links.new(noise.outputs[0], b.inputs["Height"])
    n.links.new(b.outputs[0], n.nodes["Principled BSDF"].inputs["Normal"])
    return face


def shared(colour):
    """The materials of a scene, each made once and shared by every part that uses it; colour is
    the casting's (Layout.colour)."""
    return dict(base=mat_base(colour), chrome=mat_chrome(), rubber=mat_rubber(),
                plate=mat_plain("bottom_plate", (0.35, 0.35, 0.36), 0.45, 1.0),
                feet=mat_plain("feet", (0.02, 0.02, 0.02), 0.8),
                nickel=mat_plain("nickel", (0.62, 0.6, 0.56), 0.25, 1.0),
                knob=mat_plain("knob_plastic", (0.015, 0.015, 0.015), 0.32),
                alu=mat_plain("aluminium", (0.55, 0.55, 0.56), 0.5, 1.0),
                paint=mat_plain("print_paint", (0.72, 0.71, 0.67), 0.6),
                glass=mat_plain("display_glass", (0.004, 0.005, 0.006), 0.04),
                led=mat_led(),
                cable=mat_plain("black PVC", (0.009, 0.009, 0.01), 0.39),
                bakelite=mat_plain("Bakelite", (0.007, 0.008, 0.011), 0.205),
                turned_aluminium=mat_turned_aluminium(),
                satin_nickel=mat_plain("satin nickel", (0.66, 0.59, 0.46), 0.27, 0.91),
                cream=mat_plain("cream plastic", (0.94, 0.775, 0.47), 0.285),
                bright_nickel=mat_plain("bright nickel", (0.68, 0.65, 0.59), 0.31, 0.84),
                diamond_grip=mat_diamond_grip(),
                switch_nickel=mat_plain("Nickel", (0.69, 0.61, 0.49), 0.22, 0.96),
                switch_washer=mat_plain("Nickel washer", (0.66, 0.64, 0.59), 0.29, 0.94),
                seal=mat_plain("seal", (0.01, 0.01, 0.01), 0.7),
                brushed=mat_brushed())
