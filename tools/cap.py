"""Fitted ball cap. Dimensions in metres on the shared humanoid bind pose."""
from math import cos, sin, pi, tau, hypot


def export(part, vert, head):
    vertices, indices = [], []
    team, fabric, thread = 1, 3, 6

    def add(p, n, dye):
        length = hypot(*n)
        vertices.append(vert(p, tuple(c / length for c in n), dye, (head, 0, 0, 0)))
        return len(vertices) - 1

    def strip(a, b, closed=True):
        for i in range(0 if closed else 1, len(a)):
            indices.extend((a[i-1], a[i], b[i], b[i], b[i-1], a[i-1]))

    # A slightly raised front keeps the sweatband above the eyebrows.
    def shell(t, h, relief=0):
        r = cos(h) * (1 + .12 * sin(h)) + relief / .20
        return (.199 * r * sin(t), 1.561 + (.193 + relief) * sin(h) + .034 * r * cos(t),
                .018 + .191 * r * cos(t))

    def normal(t, h):
        slope = sin(h) - .12 * cos(2*h)
        return (sin(t) * cos(h), slope, cos(t) * cos(h) - .18 * slope)

    angles = [tau*i/72 for i in range(72)]
    def ring(h, offset, dye, lift=0):
        row = []
        for t in angles:
            x, y, z = normal(t, h)
            row.append(add(shell(t, h, offset), (x, y+lift, z), dye))
        return row

    # Turned hem, narrow binding and six cloth panels under a covered top button.
    previous = ring(0, -.023, fabric, -8)
    for h, relief, lift in [(0, -.003, -4), (.012, .001, -.7), (.047, .001, 0), (.06, 0, .6)]:
        row = ring(h, relief, fabric, lift)
        strip(previous, row)
        previous = row
    previous = ring(.06, 0, team)
    for i in range(1, 15):
        row = ring(.06 + 1.43*i/14, 0, team)
        strip(previous, row)
        previous = row
    peak = add(shell(0, pi/2), (0, 1, 0), team)
    for i, p in enumerate(previous):
        indices.extend((previous[i-1], p, peak))
    for i, (r, y, slope) in enumerate([(.017, 1.751, 0), (.017, 1.757, .4), (.013, 1.763, 2)]):
        row = [add((r*sin(t), y, .018+r*cos(t)), (sin(t), slope, cos(t)), fabric)
               for t in angles[::4]]
        if i:
            strip(previous, row)
        previous = row
    peak = add((0, 1.765, .018), (0, 1, 0), fabric)
    for i, p in enumerate(previous):
        indices.extend((previous[i-1], p, peak))

    for panel in range(6):
        t = (panel+.5)*tau/6
        for i in range(15):
            h = .06 + 1.43*i/14
            w = .014 / max(.20, cos(h))
            row = [add(shell(t+j*w, h, .0024 if j == 0 else -.0002),
                       normal(t+.7*j, h), team) for j in (-1, 0, 1)]
            if i:
                strip(previous, row, False)
            previous = row

    # Bowed visor. Sample the outline by angle to keep its corners round.
    def visor(t, reach, depth):
        u = sin(t)
        inner = .171 - .068*u*u
        outer = .112 + .194*cos(t)**.75
        return (.157*u, 1.615 - .026*u*u - .010*reach + depth, inner + reach*(outer-inner))

    sweep = [pi*(i/40-.5) for i in range(41)]
    for depth, sign in [(0, 1), (-.014, -1)]:
        for i in range(9):
            row = [add(visor(t, i/8, depth), (sign*.35*sin(t), sign, sign*.075), fabric) for t in sweep]
            if i:
                strip(row, previous, False) if sign > 0 else strip(previous, row, False)
            previous = row
    def edge(depth, dye):
        return [add(visor(t, 1, depth), (sin(t), 0, cos(t)), dye) for t in sweep]

    for low, high, dye in [(-.014, -.009, fabric), (-.009, -.005, thread), (-.005, 0, fabric)]:
        strip(edge(low, dye), edge(high, dye), False)

    # Reinforced eyelets in the side and back panels.
    for panel in (1, 2, 4, 5):
        t = panel*tau/6
        center = add(shell(t, .75, .001), normal(t, .75), fabric)
        for j, (size, depth) in enumerate([(.0045, .002), (.0065, .0035), (.009, .0005)]):
            row = []
            for i in range(12):
                a = tau*i/12
                u = t + size*cos(a)/.15
                h = .75 + size*sin(a)/.19
                row.append(add(shell(u, h, depth), normal(u, h), fabric if j == 0 else thread))
            if j:
                strip(row, previous)
            else:
                for i, p in enumerate(row):
                    indices.extend((center, row[i-1], p))
            previous = row

    # Sewn two-tone star patch, curved against the front panel.
    def patch(x, y, offset, dye):
        t, h = x/.196, .43 + y/.155
        return add(shell(t, h, offset), normal(t, h), dye)

    for size, depth, dye, count in [(.048, .002, fabric, 32), (.042, .004, thread, 32),
                                    (.034, .006, fabric, 10)]:
        center = patch(0, 0, depth, dye)
        row = []
        for i in range(count):
            r = size * (.46 if count == 10 and i%2 else 1)
            a = tau*i/count
            row.append(patch(-r*sin(a), r*cos(a), depth, dye))
        for i, p in enumerate(row):
            indices.extend((center, row[i-1], p))
    part('cap', vertices, indices)
