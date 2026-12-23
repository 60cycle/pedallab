"""Freestanding expression treadle with a short right-angle patch lead."""
from dataclasses import dataclass
import math

import bpy
from .geometry import assign, cylinder, rounded_box
from .layout import mm
from .materials import brushed_grain, mat_base, mat_plain
from .model import cable, elbow, screw


@dataclass
class Expression:
    x: float
    y: float
    jack_x: float
    jack_y: float
    SHADOW_MM = 42

    def build(self, M):
        side = elbow(self.jack_x, self.jack_y, -1, M, right_wall=True)
        toe = elbow(self.x + 21 * mm, self.y + 99 * mm, -1, M)
        loop = [(self.jack_x + dx * mm, self.y + dy * mm, z * mm)
                for dx, dy, z in ((16, 23, 12), (33, 54, 3.35), (26, 91, 3.35),
                                  (37, 115, 3.35), (64, 117, 10))]
        cable(side + loop + toe[::-1], M["cable"])

        def part(name, width, toe, length, height, corner, edge, xyz, mat, parent=None):
            ob = rounded_box(name, width * mm, length * mm, height * mm, corner * mm,
                             edge * mm, taper=toe / width)
            ob.parent = parent
            ob.location = xyz
            assign(ob, mat)
            return ob

        # The casting rises from 15 mm at the heel to 27 mm at the toe.
        part("sole", 66, 80, 200, 2, 3, 0.5, (self.x, self.y, 0), M["feet"])
        base = part("expression_base", 68, 82, 202, 19, 3, 1.4,
                    (self.x, self.y, 2 * mm), mat_base("#485054"))
        for v in base.data.vertices:
            if v.co.z > 0:
                v.co.z += v.co.y * 6 / 101
                v.co.x -= math.copysign(2 * mm, v.co.x)
                v.co.y -= math.copysign(2 * mm, v.co.y)

        pivot = bpy.data.objects.new("expression_pivot", None)
        bpy.context.collection.objects.link(pivot)
        pivot.location = (self.x, self.y - 44 * mm, 33 * mm)
        part("hinge", 50, 50, 14, 17, 2, 1, (self.x, pivot.location.y, 16 * mm), M["plate"])
        axle = cylinder("axle", 3.3 * mm, 66 * mm, pivot.location, rot=(0, math.pi / 2, 0))
        assign(axle, M["chrome"])

        part("treadle", 58, 71, 192, 12, 2, 1.2, (0, 44 * mm, -6 * mm), M["chrome"], pivot)
        silver = mat_plain("satin silver", (0.72, 0.73, 0.75), 0.38, 0.82)
        brushed_grain(silver, (14, 1, 1), 320.0, 0.16, 0.012 * mm)
        part("face", 58, 71, 192, 1.2, 2, 0.45, (0, 44 * mm, 6 * mm), silver, pivot)
        for side in (-1, 1):
            pad = part("grip", 20, 24, 155, 2.4, 9.9, 0.65,
                       (side * 14.5 * mm, 44 * mm, 7.2 * mm), M["rubber"], pivot)
            pad.rotation_euler.z = -side * math.radians(1.05)
            for x, y in ((24, -47), (30, 135)):
                screw(side * x * mm, y * mm, 7.2 * mm, M, parent=pivot)
        return pivot

    @staticmethod
    def set_pedal(pivot, p):
        pivot.rotation_euler.x = math.radians(13 - 13 * p)
