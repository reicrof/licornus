"""Build the two alpha masks for a projected hazard and its remaining time."""
from math import tau
from pathlib import Path

import cairo

# Leave a filter gutter on every edge. The visible border is at 248 pixels.
sheet = cairo.ImageSurface(cairo.FORMAT_ARGB32, 1024, 512)
pen = cairo.Context(sheet)
pen.translate(256, 256)
for tile in range(2):
    if tile == 0:
        gradient = cairo.RadialGradient(0, 0, 0, 0, 0, 248)
        for distance, alpha in [(0, .18), (.65, .25), (.91, .39), (1, .64)]:
            gradient.add_color_stop_rgba(distance, 1, 1, 1, alpha)
        pen.set_source(gradient)
        pen.arc(0, 0, 248, 0, tau)
        pen.fill()
    for width, alpha in [(14, .16), (7, .42), (4, 1)]:
        pen.arc(0, 0, 248, 0, tau)
        pen.set_line_width(width)
        pen.set_source_rgba(1, 1, 1, alpha)
        pen.stroke()
    pen.translate(512, 0)

sheet.write_to_png(str(Path(__file__).resolve().parents[1] / 'assets/effects/warning.png'))
