"""Generate the shared Fieldwork impact decals. Tiles follow LcMarkKind after the blood set."""
from math import cos, sin, tau
from pathlib import Path
from random import Random

import cairo

rng = Random(1498)
sheet = cairo.ImageSurface(cairo.FORMAT_ARGB32, 512, 512)
pen = cairo.Context(sheet)


def flecks(n, radius, size, rgb):
    for _ in range(n):
        angle = rng.uniform(0, tau)
        r = radius * rng.random() ** .65
        pen.set_source_rgba(*rgb, rng.uniform(.18, .74))
        pen.arc(r * cos(angle), r * sin(angle), size * rng.random() ** 2 + .35, 0, tau)
        pen.fill()


def stain(radius, rgb, strength):
    gradient = cairo.RadialGradient(0, 0, 0, 0, 0, radius)
    for distance, alpha in [(0, 1), (.42, .8), (.8, .28), (1, 0)]:
        gradient.add_color_stop_rgba(distance, *rgb, alpha * strength)
    pen.set_source(gradient)
    pen.paint()


# Soot radiating from a shell strike.
pen.translate(128, 128)
char = (.13, .085, .06)
stain(121, char, .94)
for _ in range(64):
    pen.save()
    pen.rotate(rng.uniform(0, tau))
    pen.move_to(0, -8)
    pen.line_to(rng.uniform(58, 115), 0)
    pen.line_to(0, 8)
    pen.set_source_rgba(*char, rng.uniform(.05, .24))
    pen.fill()
    pen.restore()
flecks(410, 121, 4, char)

# Paired tread impressions with worn shoulders.
pen.translate(256, 0)
for side in (-1, 1):
    for row in range(-4, 5):
        pen.save()
        pen.translate(88 * side, 26 * row)
        pen.rotate(.12 * side)
        pen.set_source_rgba(.23, .15, .10, (.33 if abs(row) == 4 else .65))
        pen.rectangle(-23, -8, 46, 16)
        pen.fill()
        pen.restore()

# Soft dart contact on the floor, then a foam tip print on vertical cover.
for dx, dy in [(-256, 256), (256, 0)]:
    pen.translate(dx, dy)
    stain(102, (.12, .14, .21), .45)
    pen.set_source_rgba(.07, .18, .28, .8)
    pen.arc(0, 0, 57, 0, tau)
    pen.set_line_width(16)
    pen.stroke()
    flecks(70, 116, 7, (.09, .18, .26))
sheet.write_to_png(str(Path(__file__).resolve().parents[1] / 'assets/effects/impacts.png'))
