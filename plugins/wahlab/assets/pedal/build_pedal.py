"""Procedural wah pedal for the plugin UI, built after ref_target.png (top) and ref_side.jpg (heights).

  blender -b -P plugins/wahlab/assets/pedal/build_pedal.py -- art preview  # the editor's art, quick greybox (see ART)
  blender -b -P plugins/wahlab/assets/pedal/build_pedal.py -- art release  # the editor's art, Cycles: hours; resumes
  blender -P plugins/wahlab/assets/pedal/build_pedal.py -- scene [pedal]   # open the editor's scene in the Blender window

Units are metres. Y runs heel (0) -> toe (+L), Z is up, X is the pedal's right side.
"""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[3] / "core/assets"), str(HERE)]
from pedal import main
from pedal.controls import MODEL_RANGE, MODEL_STEPS
from pedal.layout import Layout, mm
import rocker
from rocker import MARGIN

RESPONSE_STEPS, RESPONSE_RANGE = 5, 120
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
ROW_FOOT = BAND_Y[1][0] - 28 * mm                                      # footswitch row
DISPLAY_W, DISPLAY_H = rocker.RK_W_TOE, 48 * mm   # bezel, as wide as the rocker's toe; glass 6 mm smaller
                                           # (ends MARGIN above the rocker's toe)
DISPLAY_Y = BAND_Y[0][1] - DISPLAY_H / 2   # chrome bezel top flush with the panels' top
DISPLAY_X = rocker.PEDAL_X   # orthographic camera keeps both on the same centreline
TOP_X0 = PANEL_X["input"][0] - MARGIN
TOP_X1 = DISPLAY_X + DISPLAY_W / 2 + MARGIN
TOP_Y1 = BAND_Y[0][1] + MARGIN
TOP_Y0 = ROW_FOOT - 24 * mm


def controls(ui):
    def at(key, frac):
        x0, x1 = PANEL_X[key]
        return x0 + (x1 - x0) * frac

    (b1_lo, b1_hi), (b2_lo, b2_hi) = BAND_Y
    for key, text in (("input", "INPUT"), ("wah", "WAH"), ("output", "OUTPUT")):
        ui.panel(text, *PANEL_X[key], b1_lo, b1_hi)
    ui.panel("AUTO", *PANEL_X["auto"], b2_lo, b2_hi)

    # INPUT: what is plugged in, how hard it hits the circuit
    xi = at("input", 0.5)
    ui.three_way("toggle_source", "SOURCE", xi, ROWS[0], ("BUF", "SC", "HB"))
    ui.cont_knob("knob_input", "DRIVE", xi, ROWS[1], "0", "+36")

    # WAH: which circuit, how the pedal sweeps it, its resonance and where the sweep sits
    xb, xc = at("wah", 0.25), at("wah", 0.74)
    ui.step_knob("knob_model", "MODEL", xb, ROWS[0], MODEL_STEPS, MODEL_RANGE)
    ui.step_knob("knob_response", "RESPONSE", xc, ROWS[0], RESPONSE_STEPS, RESPONSE_RANGE,
              ("ORIG", "EVEN", "LIN", "HEEL", "TOE"))   # order of wah::Response
    ui.cont_knob("knob_q", "Q", xb, ROWS[1], "LO", "HI", angle=0)
    ui.cont_knob("knob_range", "RANGE", xc, ROWS[1], "-12", "+12", angle=0)

    # OUTPUT: level, and how much the boost footswitch adds
    xo = at("output", 0.5)
    ui.cont_knob("knob_output", "LEVEL", xo, ROWS[0], "-36", "+12", angle=0)
    ui.cont_knob("knob_boost", "BOOST", xo, ROWS[1], "0", "+12")

    # AUTO: an envelope follower or LFO moves the pedal; main controls on top, timing below
    xs = [at("auto", f) for f in (1 / 6, 3 / 6, 5 / 6)]
    ui.three_way("toggle_auto", "MODE", xs[0], ROWS[2], ("OFF", "ENV", "LFO"))
    ui.cont_knob("knob_sens", "SENS", xs[1], ROWS[2], "0", "10", angle=0)
    ui.cont_knob("knob_depth", "DEPTH", xs[2], ROWS[2], "DN", "UP", angle=0)
    ui.cont_knob("knob_attack", "ATTACK", xs[0], ROWS[3], "1", "200")
    ui.cont_knob("knob_release", "RELEASE", xs[1], ROWS[3], "20", "2k")
    ui.cont_knob("knob_rate", "RATE", xs[2], ROWS[3], "0.1", "10")

    # footswitches: wah on/off on the left, boost on the right, an LED above each
    for name, text, x in (("wah", "WAH ON/OFF", xs[0]), ("boost", "BOOST", xs[2])):
        ui.switch(name, text, x, ROW_FOOT)


main(Layout(__file__, controls, (TOP_X0, TOP_X1, TOP_Y0, TOP_Y1), 210 * mm,
            (DISPLAY_X, DISPLAY_Y, DISPLAY_W, DISPLAY_H), rocker=rocker))
