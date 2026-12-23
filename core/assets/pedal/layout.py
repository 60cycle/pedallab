"""Units, the casting's dimensions, and the Layout a lab describes its pedal with."""
from dataclasses import dataclass
from typing import Callable

from mathutils import Vector

mm = 0.001
FEET = 6 * mm
DECK_SLOPE = 14 * mm    # the casting's sides slope in this much from the floor to the top
DECK_CORNER = 12 * mm   # corner radius (seen from above)
DECK_H = 26 * mm        # deck height above the feet; the pedal body rises above it


@dataclass
class Layout:
    script: str
    controls: Callable
    top: tuple  # flat deck bounds x0, x1, y0, y1
    jack_y: float  # side jack position, or EXP position with rear_jacks
    display: tuple  # centre x, y and outer width, height
    colour: str | None = None  # sRGB hex, default is WahLab's black finish
    rocker: object = None
    camera_distance: float = 2.02
    corner_radius: float = DECK_CORNER
    panel_radius: float = 4 * mm
    print_height: float = 1.0
    label_lift: float = 0.0  # tuck the end values and titles closer to the knobs
    heel_flare: float = 0.0  # widen and extend the top face at the footswitch end
    frame_size: tuple = (1580, 1060)
    extra_width: int = 0  # extend the frame on the right, in frame_size pixels
    rear_jacks: bool = False  # input and output on the back edge

    @property
    def glass_radius(self):
        """Corner radius of the display glass, which the editor draws over."""
        return max(2.5 * mm, self.panel_radius - 3 * mm)

    @property
    def target(self):
        left, right, bottom, top = self.top
        dx = self.extra_width / self.frame_size[1] * self.camera_distance * 36 / 200
        return Vector(((left + right + dx) / 2, (bottom + top) / 2, 0.03))
