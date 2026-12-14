"""Run in Blender with -- art preview, -- art release or -- scene."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "core/assets/pedal"))
from pedal import (Layout, MARGIN, MODEL_RANGE, MODEL_STEPS, Nodes, assign, label,
                   main, mat_plain, mat_rubber, mm, print_line, rounded_box)


CORNER = 28 * mm


def switch_plate(x, y, z):
    """Tapered rubber grip with a smooth band for the switch legend."""
    # A thin nickel backing follows the taper, exposed around the rubber.
    rim = rounded_box("grip_rim", 60.5 * mm, 47.5 * mm, 0.9 * mm, 9.25 * mm, 0.32 * mm, taper=0.43)
    rim.location = (x, y, z)
    nickel = mat_plain("brushed_nickel", (0.66, 0.62, 0.55), 0.33, 0.94)
    nodes = Nodes(nickel)
    grain = nodes.new("ShaderNodeVectorMath")
    grain.operation = "MULTIPLY"
    grain.inputs[1].default_value = (1, 24, 1)
    nodes.link(nodes.new("ShaderNodeTexCoord").outputs["Object"], grain.inputs[0])
    noise = nodes.new("ShaderNodeTexNoise", Scale=240.0, Detail=2.0)
    nodes.link(grain.outputs[0], noise.inputs["Vector"])
    bump = nodes.new("ShaderNodeBump", Strength=0.3, Distance=0.025 * mm)
    nodes.link(noise.outputs["Fac"], bump.inputs["Height"])
    nodes.link(bump.outputs["Normal"], nodes.bsdf.inputs["Normal"])
    assign(rim, nickel)
    z += 0.8 * mm
    rubber = mat_rubber()
    plate = rounded_box("switch_plate", 58 * mm, 45 * mm, 1.4 * mm, 8 * mm, 0.4 * mm, taper=0.42)
    plate.location = (x, y, z)
    assign(plate, rubber)

    # Intersect each rib with the rounded perimeter so the tread follows the taper.
    def limits(u):
        hits = []
        for edge in plate.data.edges:
            a, b = (plate.data.vertices[i].co for i in edge.vertices)
            if min(a.x, b.x) <= u < max(a.x, b.x):
                hits.append(a.y + (b.y - a.y) * (u - a.x) / (b.x - a.x))
        return min(hits), max(hits)

    for i in range(-10, 11):
        dx = i * 2.45 * mm
        lo, hi = limits(abs(dx) + 0.8 * mm)
        rib = rounded_box("grip_rib", 1.65 * mm, hi - lo - 1.2 * mm, 1.5 * mm, 0.65 * mm, 0.55 * mm)
        rib.location = (x + dx, y + (lo + hi) / 2, z + 1.25 * mm)
        assign(rib, rubber)

    band = rounded_box("switch_legend", 42 * mm, 8 * mm, 1.6 * mm, 3 * mm, 0.5 * mm)
    band.location = (x, y - 15 * mm, z + 1.25 * mm)
    assign(band, rubber)
    return z + 2.85 * mm


def wordmark(x, y, z, paint):
    mark = label("FuzzLab", x, y, z, 8.05 * mm, paint)
    mark.data.shear = 0.21
    mark.data.space_character = 1.0
    mark.data.offset = 0.13 * mm
    for side in (-1, 1):
        for row in (-1, 0, 1):
            y0 = y + row * 1.45 * mm
            x0 = x + row * 0.35 * mm
            print_line(x0 + side * 17 * mm, y0, x0 + side * (25 - 2.5 * abs(row)) * mm, y0, z, 0.72 * mm, paint)


def layout():
    # Three controls per column. A model's third knob (Tone) is on the display, not the pedal.
    span = 95 * mm
    side = span - 29 * mm
    centre = span - 66 * mm
    top, bottom = 212 * mm, 38 * mm
    upper, middle, lower = 175 * mm, 121 * mm, 67 * mm

    screen_left = span - 58 * mm
    screen_x = (span + screen_left) / 2

    def controls(ui):
        wordmark(screen_x, top + MARGIN / 2, ui.surface, ui.paint)
        ui.panel("INPUT", -span, -span + 58 * mm, bottom, top)
        ui.three_way("toggle_source", "SOURCE", -side, upper, ("BUF", "SC", "HB"))
        ui.cont_knob("knob_input", "DRIVE", -side, middle, "-12", "+24", angle=-45)
        ui.cont_knob("knob_guitarvol", "GUITAR", -side, lower, "0", "10", angle=135)

        ui.panel("FUZZ", -centre, centre, bottom, top)
        ui.step_knob("knob_model", "MODEL", 0, upper, MODEL_STEPS, MODEL_RANGE)
        ui.cont_knob("knob_volume", "VOLUME", 0, middle, "0", "10", angle=54)
        ui.cont_knob("knob_fuzz", "FUZZ", 0, lower, "0", "10", angle=135)

        ui.panel("OUTPUT", span - 58 * mm, span, 91 * mm, 159 * mm)
        ui.cont_knob("knob_output", "LEVEL", side, middle, "-36", "+24", angle=27)
        ui.switch("fuzz", "FUZZ ON/OFF", side, 60.5 * mm, mount=switch_plate)

    return Layout(__file__, controls,
                  top=(-span - MARGIN, span + MARGIN, bottom - MARGIN, top + MARGIN),
                  jack_y=upper, display=(screen_x, 189.5 * mm, span - screen_left, 45 * mm),
                  colour="#6b1e1a", corner_radius=CORNER, panel_radius=CORNER - MARGIN,
                  camera_distance=1.48)


main(layout())
