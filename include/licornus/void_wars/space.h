#pragma once
typedef struct {
    LcPlot *plot;
    LcXZ eye;
    float scale;
} View;
static LcXZ screen(View v, LcXZ p) {
    return (LcXZ){640 + v.scale * (p.x - v.eye.x), 360 - v.scale * (p.z - v.eye.z)};
}
static bool visible(View v, LcXZ p, float reach) {
    LcXZ q = screen(v, p);
    return fabsf(q.x - 640) < 640 + reach * v.scale && fabsf(q.z - 360) < 360 + reach * v.scale;
}
static void neon(View v, LcXZ a, LcXZ b, float w, unsigned rgb, int alpha, int halo) {
    a = screen(v, a);
    b = screen(v, b);
    lc_stroke(v.plot, a.x, a.z, b.x, b.z, fmaxf(w * v.scale, 1), rgb, alpha, halo);
}
static void arc(View v, LcXZ p, float rad, float start, float angle, int steps, float w, unsigned rgb,
                int alpha, int halo) {
    if (!visible(v, p, rad)) {
        return;
    }
    LcXZ a = advance(p, unit(start), rad);
    for (int j = 1; j <= steps; j++) {
        LcXZ b = advance(p, unit(start + angle * j / steps), rad);
        neon(v, a, b, w, rgb | LC_FLUSH_ENDS, alpha, halo);
        a = b;
    }
}
static void ring(View v, LcXZ p, float rad, int n, float w, unsigned rgb, int alpha) {
    arc(v, p, rad, 0, 2 * LC_PI, n, w, rgb, alpha, w > .05f ? alpha / 5 : 0);
}
static void starfield(View v) {
    v.plot->background = 0x090a0f;
    unsigned seed = 744;
    for (int i = 0; i < 242; i++) {
        int k = i < 162 ? 0 : i < 220 ? 1 : 2;
        const float factor[] = {.864f, 2.16f, 5.04f};
        const unsigned color[] = {0x669acb, 0xb5d8ff, 0xffefd5};
        float x = fmodf(2560 + lc_draw(&seed, 1280) - v.eye.x * factor[k], 1280);
        float y = fmodf(1440 + lc_draw(&seed, 720) + v.eye.z * factor[k], 720);
        lc_stroke(v.plot, x, y, x + 1.4f + k * .56f, y, 1.1f + .65f * k, color[k], 150 + 40 * k, k * 10);
    }
}
static void base(View v, const Base *p, int t, unsigned c) {
    LcXZ h = p->at;
    if (!p->hp || !visible(v, h, 3)) {
        return;
    }
    ring(v, h, 2.2f, 6, .095f, c, 255);
    ring(v, h, .8f, 6, .055f, c, 255);
    for (int j = 0; j < 6; j++) {
        LcXZ n = unit(j * LC_PI / 3);
        neon(v, advance(h, n, 1.1f), advance(h, n, 1.8f), .06f, c, 240, 50);
    }
    int bars = (30 * p->hp + p->maximum - 1) / p->maximum;
    for (int k = 0; k < 30; k++) {
        bool flash = p->hit > t && k == bars;
        if (k >= bars && !flash) {
            continue;
        }
        float a = LC_PI * .5f - k * (2 * LC_PI / 30);
        unsigned tint = flash ? 0xffffff : c;
        neon(v, advance(h, unit(a), 2.75f), advance(h, unit(a + 7 * LC_PI / 180), 2.75f), .12f,
             tint | LC_FLUSH_ENDS, 255, 93);
    }
}
static LcXZ local(const Pilot *p, float x, float y) {
    return advance(advance(p->p, p->aim, y), (LcXZ){p->aim.z, -p->aim.x}, x);
}
static void ship(View v, const Pilot *p, int t, unsigned c) {
    LcXZ h = p->p;
    if (p->bombEnd > t) {
        float age = (180 + t - p->bombEnd) / 60.f,
              flash = .5f + .5f * cosf(2 * LC_PI * (1.5f * age + .75f * age * age));
        ring(v, p->bomb, gravity, 78, .1f, VIOLET, 110 + 145 * flash);
        for (int j = 0; j < 3; j++) {
            ring(v, p->bomb, gravity * (1 - fmodf(age * 1.3f + j / 3.f, 1)), 48, .06f, VIOLET,
                 66 + 110 * flash);
        }
        ring(v, p->bomb, .45f, 10, .17f, 0xffffff, 255);
    }
    if (!p->hp) {
        return;
    }
    if (p->beamEnd > t) {
        float fade = (p->beamEnd - t) / 90.f;
        LcXZ a = local(p, 0, .9f), b = local(p, 0, 50.8f);
        float flux = (.86f + .14f * cosf(t * 1.8f)) * sqrtf(fade);
        // Flat start cap keeps the three-unit damage envelope ahead of the nose.
        neon(v, a, b, 3, c | LC_FLUSH_ENDS, 62 * fade, 17);
        for (int side = -1; side <= 1; side += 2) {
            float w = side * 1.42f;
            neon(v, local(p, 0, .9f), local(p, w, 2.4f), .08f, c, 220 * flux, 78);
            neon(v, local(p, w, 2.4f), local(p, w, 50), .065f, c, 186 * flux, 53);
        }
        neon(v, a, b, .78f * flux, c | LC_FLUSH_ENDS, 249 * flux, 192 * flux);
        neon(v, a, b, .23f * flux, 0xf6ffff, 255 * sqrtf(flux), 84 * flux);
        ring(v, a, .33f * flux, 12, .115f, 0xffffff, 205 * flux);
    }
    if (p->waveEnd > t) {
        ring(v, p->wave, (25 + t - p->waveEnd) * .5f, 48, .13f, c, 235);
    }
    if (!visible(v, h, 2)) {
        return;
    }
    float f = lc_clamp(1 - (p->waveAt - t) / 300.f, 0, 1);
    arc(v, h, 1.22f, LC_PI * .5f, -2 * LC_PI * f, 28, .045f, c, 230, 0);
    for (int k = 0; k < p->shield; k++) {
        arc(v, h, 1.3f, (.5f - k * 2 / 3.f) * LC_PI, 1.97f, 9, .105f, 0x408aff, 255, 100);
    }
    if (p->immune > t) {
        for (int j = 0; j < 12; j++) {
            arc(v, h, 1.52f, j * LC_PI / 6, .21f, 1, .05f, ICE, 148, 5);
        }
    }
    LcXZ tip = local(p, 0, .9f);
    for (int k = -1; k <= 1; k += 2) {
        LcXZ a = local(p, .54f * k, -.6f), b = local(p, .2f * k, -.4f), d = lc_sub(a, tip);
        neon(v, tip, a, .045f, c, 85, 0);
        neon(v, a, b, .045f, c, 150, 0);
        neon(v, b, local(p, 0, -.55f), .045f, c, 160, 0);
        neon(v, local(p, 0, .4f), local(p, .17f * k, -.15f), .026f, c, 165, 0);
        for (int j = 0; j < 3; j++) {
            bool flash = j == p->hp && p->hurt >= t;
            float u = .035f + j * .33f;
            LcXZ l = advance(tip, d, u), r = advance(tip, d, u + .19f);
            neon(v, l, r, .106f, flash ? 0xffffff : c, j < p->hp || flash ? 255 : 42, j < p->hp ? 108 : 0);
        }
    }
    neon(v, local(p, -.17f, -.15f), local(p, .17f, -.15f), .03f, c, 150, 0);
    for (int j = 0; j < 4; j++) {
        LcXZ axis = unit(j * LC_PI / 2);
        float power = -lc_dot(axis, p->thrust);
        if (power > .01f) {
            neon(v, advance(h, axis, .42f), advance(h, axis, .55f + power * (.32f + .12f * sinf(t * 1.4f))),
                 .104f, 0xe5f8ff, 245, 116);
        }
    }
    if (squared(p->v) > 1) {
        neon(v, advance(h, p->v, -.035f), advance(h, p->v, -.13f), .045f, c, 107, 14);
    }
}
static void stations(View v, const Sector *g) {
    const unsigned tint[] = {MINT, GOLD, VIOLET};
    for (int k = 0; k < 3; k++) {
        LcXZ p = docks[k];
        if (!visible(v, p, 3)) {
            continue;
        }
        ring(v, p, 1.7f, 6, .085f, tint[k], 255);
        ring(v, p, 2.4f, 28, .05f, tint[k], 65);
        if (!k) {
            ring(v, p, .8f, 6, .07f, MINT, 255);
            for (int j = 0; j < 2; j++) {
                LcXZ n = unit(j * LC_PI * .5f);
                neon(v, advance(p, n, -.35f), advance(p, n, .35f), .12f, MINT, 255, 50);
            }
        }
        if (k == 1) {
            for (int j = -1; j <= 1; j++) {
                neon(v, lc_add(p, (LcXZ){-.65f, .3f * j - .38f}), lc_add(p, (LcXZ){.65f, .3f * j + .38f}),
                     j ? .06f : .16f, GOLD, 255, 70);
            }
        }
        if (k == 2) {
            ring(v, p, .3f, 10, .1f, 0xffffff, 255);
            for (int j = 0; j < 3; j++) {
                arc(v, p, .85f, j * 2 * LC_PI / 3 + g->t * .03f, 1.55f, 6, .08f, VIOLET, 235, 33);
            }
        }
    }
}
static void debris(View v, const Sector *g) {
    for (int k = 0; k < g->drops; k++) {
        Drop d = g->drop[k];
        if (!visible(v, d.p, 1.5f)) {
            continue;
        }
        unsigned color = hue[d.kind];
        ring(v, d.p, 1.35f, 4, .07f, color, 255);
        if (d.kind < 2) {
            for (int j = -1; j <= 1; j++) {
                LcXZ a = lc_add(d.p, (LcXZ){-.44f, -.32f});
                if (!d.kind) {
                    neon(v, a, lc_add(d.p, (LcXZ){.4f + j * .25f, .3f - j * .25f}), .08f, color, 255, 47);
                } else {
                    neon(v, advance(d.p, unit(.45f + j * 2.09f), -.5f),
                         advance(d.p, unit(2.54f + j * 2.09f), -.5f), .09f, color, 255, 43);
                }
            }
        } else if (d.kind == 3) {
            for (int j = -1; j <= 1; j++) {
                neon(v, lc_add(d.p, (LcXZ){j * .36f - .18f, -.32f}),
                     lc_add(d.p, (LcXZ){j * .36f + .18f, .32f}), .1f, color, 255, 50);
            }
        } else {
            ring(v, d.p, .53f, d.kind == 2 ? 9 : 5, .11f, color, 255);
        }
    }
    for (int j = 0; j < g->rocks; j++) {
        Rock b = g->rock[j];
        float rad = radius(b);
        if (!visible(v, b.p, b.fuse ? 8 : rad + 1)) {
            continue;
        }
        unsigned c = b.slot >= 0 || b.hp ? GOLD : b.hot ? 0xff5522 : 0x92adcb;
        if (b.fuse) {
            ring(v, b.p, 8, 34, .08f, c, 110 + 90 * sinf(.7f * g->t));
        }
        if (b.hp) {
            neon(v, b.p, advance(b.p, b.v, -1.7f), 1.8f, GOLD, 54, 35);
        }
        unsigned seed = b.id + 113;
        LcXZ prev = advance(b.p, unit(b.angle), rad);
        int n = b.size * 2 + 6;
        for (int k = 1; k <= n; k++) {
            float angle = b.angle + k * 2 * LC_PI / n;
            LcXZ next = advance(b.p, unit(angle), k == n ? rad : rad * (.78f + lc_draw(&seed, 40) * .01f));
            neon(v, prev, next, b.slot >= 0 || b.hp ? .115f : .075f, c, 228, b.slot >= 0 || b.hp ? 97 : 21);
            if (b.hot && !(k % 3)) {
                neon(v, next, advance(b.p, unit(angle - .2f), rad * .35f), .085f, c, 230, 78);
            }
            prev = next;
        }
    }
    for (int j = 0; j < g->coins; j++) {
        LcXZ p = g->coin[j].p;
        if (!visible(v, p, .3f)) {
            continue;
        }
        ring(v, p, .23f, 4, .105f, GOLD, 245);
    }
    for (int k = 0; k < g->warnings; k++) {
        ring(v, g->warning[k], 3.2f, 20, .1f, GOLD, 144 + 100 * sinf(g->t * .2f));
    }
    for (int k = 0; k < SPARKS; k++) {
        Spark s = g->spark[k];
        float age = (g->t - s.start) / 30.f;
        if (!s.start || age >= 1 || !visible(v, s.p, s.radius)) {
            continue;
        }
        if (s.radius >= 2) {
            ring(v, s.p, s.radius * sqrtf(age), 22, .07f, s.rgb, 180 * (1 - age));
        }
        for (int j = 0; j < 9; j++) {
            LcXZ d = lc_mul(unit(j * 2.4f + s.start), s.radius * (.4f + .2f * (j % 4)));
            neon(v, advance(s.p, d, age * .74f), advance(s.p, d, age + .14f), .07f, s.rgb, 255 * (1 - age),
                 25);
        }
    }
}
