"""An all-metal toggle: a hex nut, a threaded collar and a round-tipped lever. It takes the place
of controls.toggle, with the same arguments, in a lab that sets it before its controls are laid
out. In a module of its own, as only the labs that import it are rendered from it."""
import bpy

from .controls import set_toggle
from .geometry import assign, cylinder, lathe
from .layout import mm


def metal_toggle(x, y, z, pos, M, name="toggle_source"):
    """pos -1 / 0 / +1 as in controls.toggle, so set_toggle and the art's layers work on it."""
    def part(label, path, material, parent=None):
        ob = lathe(label, [(r * mm, h * mm) for r, h in path], 96)
        if parent:
            ob.parent = parent
        else:
            ob.location = (x, y, z)
        assign(ob, material)

    nut = cylinder("nut", 8 * mm, 3 * mm, (x, y, z + 1.5 * mm), verts=6)
    nut.data.shade_flat()
    chamfer = nut.modifiers.new("chamfer", "BEVEL")
    chamfer.width, chamfer.segments, chamfer.harden_normals = 0.45 * mm, 3, True
    assign(nut, M["bright_nickel"])

    thread = [(3.5, 2.8), (5.3, 2.8)]
    for i in range(4):
        h = 3 + i * 0.6
        thread += [(5.05, h), (5.35, h + 0.25), (5.05, h + 0.55)]
    part("collar", thread + [(5.05, 5.55), (4.75, 5.9), (3.8, 5.9), (3.5, 5.6), (3.5, 2.8)], M["bright_nickel"])
    part("socket", [(0, 3), (3.6, 3), (3.6, 4.6), (0, 4.6)], M["feet"])

    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z + 5.3 * mm)
    part("lever", [(0, -1), (2.7, -0.4), (2.65, 0.5), (2.1, 1.3), (1.45, 1.9), (1.3, 2.6), (1.5, 6.5),
                   (1.85, 9.6), (2.2, 11.2), (2.45, 12.3), (2.45, 13), (2.25, 13.8), (1.8, 14.5),
                   (1.1, 15), (0.5, 15.2), (0, 15.25)], M["nickel"], root)
    set_toggle(root, pos)
    return root
