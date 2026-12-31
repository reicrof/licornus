"""Bake small, antialiased, alpha-masked gameplay indicators. Requires pycairo."""
import math
from pathlib import Path
import cairo

root = Path(__file__).resolve().parents[1] / "games"


def sprite(game, name, draw):
    image = cairo.ImageSurface(cairo.FORMAT_ARGB32, 512, 512)
    ctx = cairo.Context(image)
    ctx.scale(5.12, 5.12)
    draw(ctx)
    image.write_to_png(str(root / game / 'assets/images' / (name + '.png')))


def ink(ctx, rgb, alpha=1):
    ctx.set_source_rgba(*(n / 255 for n in bytes.fromhex(rgb)), alpha)


def acorn(c, live):
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    c.set_line_width(11)
    ink(c, '281615')
    c.move_to(48, 35)
    c.curve_to(48, 13, 57, 10, 62, 8)
    c.stroke()
    c.move_to(16, 40)
    c.curve_to(15, 71, 31, 80, 50, 95)
    c.curve_to(67, 82, 86, 69, 84, 40)
    c.close_path()
    grad = cairo.RadialGradient(37, 49, 1, 40, 49, 49)
    grad.add_color_stop_rgb(0, *( (1,.91,.53) if live else (.28,.24,.20) ))
    grad.add_color_stop_rgb(1, *( (.92,.39,.06) if live else (.12,.10,.10) ))
    c.set_source(grad)
    c.fill_preserve()
    ink(c,'351c0b')
    c.set_line_width(6)
    c.stroke()
    c.move_to(9,43)
    c.curve_to(11,7,88,7,91,43)
    c.curve_to(87,52,14,52,9,43)
    ink(c,'8f4822' if live else '352422')
    c.fill_preserve()
    ink(c,'2b1511')
    c.stroke()
    if live:
        ink(c,'ffd892')
        c.move_to(24,33)
        c.line_to(43,26)
        c.stroke()
        ink(c,'fffada')
        c.move_to(31,58)
        c.line_to(36,67)
        c.stroke()


def halo(c):
    g = cairo.RadialGradient(50,50,0,50,50,50)
    for r,a in ((0,0),(.52,0),(.65,.2),(.72,.83),(.76,.44),(1,0)):
        g.add_color_stop_rgba(r, 1, .83, .21, a)
    c.set_source(g)
    c.paint()
    c.arc(50, 50, 36, 0, math.tau)
    c.set_line_width(2)
    ink(c,'fffad9')
    c.stroke()


def ring(c):
    for width,alpha in [(7,.11),(4,.22),(2.3,1)]:
        c.arc(50,50,45,0,math.tau)
        c.set_line_width(width)
        ink(c,'ffffff',alpha)
        c.stroke()


for live in (False,True):
    sprite('lord_of_the_forest', 'seed' if live else 'husk', lambda c: acorn(c,live))
sprite('double_d_bounce', 'aura', halo)
for game in ('lord_of_the_forest','tank_rumble'):
    sprite(game,'ring',ring)
