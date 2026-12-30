"""Draw the four vector particle shapes in the Licornus wind sheet. Requires pycairo."""
from pathlib import Path

import cairo

sheet = cairo.ImageSurface(cairo.FORMAT_ARGB32, 4 * 256, 256)
pen = cairo.Context(sheet)


def strand(x, top, bottom, bend, width, alpha):
    """Taper both ends of an arc. Fieldwork orients the top along the flow."""
    dy = bottom - top
    pen.move_to(x, top)
    pen.curve_to(x + bend + width, top + .35 * dy, x + bend + width, top + .62 * dy, x, bottom)
    pen.curve_to(x + bend - width, top + .62 * dy, x + bend - width, top + .35 * dy, x, top)
    pen.set_source_rgba(1, 1, 1, alpha)
    pen.fill()


for bend, width, length in [(31, 4, 248), (-20, 3, 228), (12, 5, 214), (-36, 4, 246)]:
    top = 128 - length / 2
    strand(128, top, 256 - top, bend, width * 2.5, .12)
    strand(128, top, 256 - top, bend, width, 1)
    if abs(bend) > 20:
        strand(128 + bend * .65, top + 28, 160, bend * .7, 2.1, .65)
    pen.translate(256, 0)

sheet.write_to_png(str(Path(__file__).resolve().parents[1] / 'assets/effects/wind.png'))
