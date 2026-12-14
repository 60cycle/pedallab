"""WahLab treadle geometry, travel and stage reflections."""
import os
import math
import bmesh
import bpy
from pedal import (DECK_H, FEET, MARGIN, assign, cylinder, mat_chrome, mesh_obj, mm, rounded_box)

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
PEDAL_X = -25.5 * mm + MARGIN + RK_W_TOE / 2   # rocker centre: MARGIN right of the OUTPUT panel
PEDAL_Y = -30 * mm        # rocker moved toward the heel edge, so the display fits above its toe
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


def build(M):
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
    assign(frame, mat_chrome(worn_surface_z=RK_T))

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


def set_pedal(pivot, p):
    """p = 0 heel down .. 1 toe down"""
    pivot.rotation_euler = (math.radians(ANGLE_HEEL + (ANGLE_TOE - ANGLE_HEEL) * p), 0, 0)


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
