"""Mesh helpers, and what is printed on the deck: labels, scales, lines, the tread's wordmark."""
import math

import bmesh
import bpy
from mathutils import Vector

from .layout import mm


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
            bm.faces.new(quad)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return mesh_obj(name, bm)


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


def label_left(text, x, y, z, size, mat):
    ob = label(text, x, y, z, size, mat)
    ob.data.align_x = "LEFT"
    return ob


def print_line(x0, y0, x1, y1, z, w, mat):
    bpy.ops.mesh.primitive_cube_add(size=1, location=((x0 + x1) / 2, (y0 + y1) / 2, z + 0.03 * mm))
    ob = bpy.context.object
    ob.scale = (math.hypot(x1 - x0, y1 - y0), w, 0.06 * mm)
    ob.rotation_euler = (0, 0, math.atan2(y1 - y0, x1 - x0))
    assign(ob, mat)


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


def tread_wordmark(text, y, z, paint):
    mark = label(text, 0, y, z, 10.5 * mm, paint)
    mark.data.shear = 0.21
    mark.data.space_character = 1.0
    mark.data.offset = 0.21 * mm
    bpy.context.view_layer.update()
    mark.scale.x = 45 * mm / mark.dimensions.x
    for side in (-1, 1):
        for row in (-1, 0, 1):
            y0 = y + row * 1.45 * mm
            x0 = row * 0.35 * mm
            print_line(x0 + side * 24 * mm, y0, x0 + side * (32 - abs(row)) * mm, y0, z, 0.72 * mm, paint)
