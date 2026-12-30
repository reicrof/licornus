#pragma once
// Fit the 1,500-unit sun inside the host's ordinary perspective clip range.
static const float scale = .17f;
static LcVec small(LcVec p) { return lc_vmul(p, scale); }
static bool part(LcScene *s, const char *name, LcVec p, float yaw, float size, unsigned rgb) {
    p = small(p);
    return lc_prop(s, name, p.x, p.y, p.z, yaw, size * scale, rgb);
}
static void bar(LcScene *s, LcVec a, LcVec b, float w, unsigned color) {
    lc_segment(s, small(a), small(b), w * scale, color);
}
static LcVec tilted(LcVec p, float pitch, float roll) {
    float c = cosf(pitch), s = sinf(pitch);
    p = (LcVec){p.x, p.y * c - p.z * s, p.y * s + p.z * c};
    c = cosf(roll);
    s = sinf(roll);
    return (LcVec){p.x * c - p.y * s, p.x * s + p.y * c, p.z};
}
static void car(const Race *g, const LcRound *r, LcScene *s, int i) {
    const Car *p = g->car + i;
    int t = g->t;
    if (p->finish && i) {
        return;
    }
    float a = heading(p->p.z), yaw = -a - p->yaw;
    LcVec pivot = world(p->p);
    float flip = lc_clamp((p->flip - t) / 60.f, 0, 1), arc = sinf(flip * LC_PI);
    float pitch = -2 * LC_PI * (1 - flip), roll = swing(p, t) * copysignf(LC_PI / 6, p->cable.sweep);
    if (!flip) {
        pitch = 0;
    }
    pivot.y += arc * 3;
    unsigned color = p->end[GHOST] > t ? 0xc8ffe7 : r->color[i];
    if (part(s, "paint", pivot, yaw, 1, color)) {
        lc_prop_angles(s, pitch, roll, false);
    }
    if (part(s, "trim", pivot, yaw, 1, p->end[GHOST] > t ? 0x77b9ad : 0xffffff)) {
        lc_prop_angles(s, pitch, roll, false);
    }
    if (fabsf(p->p.z - g->car[0].p.z) < 135) {
        for (int k = -1; k <= 1; k += 2) {
            for (int j = -1; j <= 1; j += 2) {
                LcVec offset = tilted((LcVec){.785f * k, .391f, 1.346f * j}, pitch, roll);
                LcVec hub = lc_vadd(pivot, local(offset, yaw));
                if (part(s, k < 0 ? "left_wheel" : "right_wheel", hub, yaw - (j < 0 ? 1.5f * p->yaw : 0), 1,
                         0xffffff)) {
                    lc_prop_angles(s, pitch - p->spin, roll, false);
                }
            }
        }
    }
    if (p->end[FIELD] > t || p->end[GHOST] > t) {
        part(s, "aura", roof(p->p, .75f), yaw + t * .026f, 2.55f,
             p->end[FIELD] > t ? tint[FIELD] : tint[GHOST]);
    }
    if (fabsf(p->p.z - g->car->p.z) > 50) {
        return;
    }
    if (t < p->flare && (p->flare - t) % 4 == 2) {
        lc_emit(s, small(roof(p->p, .72f)), p->color, t * 13 + i,
                (LcParticles){.life = .31f,
                              .velocity = {0, .56f, 0},
                              .radius = .038f,
                              .endRadius = .003f,
                              .spread = 2,
                              .gravity = 1.6f,
                              .opacity = .92f,
                              .count = 17});
    }
    bool trail = p->slow > t || p->fast > t || p->ice > t || p->end[JUMP] > t;
    unsigned glow = p->ice > t ? CYAN : p->slow > t ? PINK : GOLD;
    for (int k = -1; k <= 1; k += 2) {
        LcVec pipe = lc_vadd(pivot, local(tilted((LcVec){k * .69f, .53f, 2.28f}, pitch, roll), yaw));
        LcVec end = lc_vadd(pipe, local(tilted((LcVec){k * .08f, 0, .08f}, pitch, roll), yaw));
        bar(s, pipe, end, .115f, trail ? glow : 0xff2654);
        lc_emission(s, trail ? 9 : 4);
        if (i == 0) {
            lc_halo(s, small(end), (LcVec){.155f, .155f, .22f}, trail ? glow : 0xff1854,
                    trail ? 3.2f : 1.8f);
        }
        if (trail) {
            LcVec plume = local(tilted((LcVec){0, .15f, 2.8f}, pitch, roll), yaw);
            lc_emit(s, small(end), glow, t * 43 + i * 3 + k,
                    (LcParticles){.velocity = plume,
                                  .life = .14f,
                                  .radius = .046f,
                                  .endRadius = .001f,
                                  .spread = .31f,
                                  .opacity = .84f,
                                  .count = 4});
        }
    }
}
static void devices(LcScene *s, const Race *g, int i) {
    const Car *p = g->car + i;
    int t = g->t;
    const Cable *c = &p->cable;
    if (c->flying || (c->latched && t - c->latched < (c->other < 0 ? 90 : 42))) {
        LcVec end = !c->flying && c->other >= 0 ? roof(g->car[c->other].p, .75f) : c->end;
        bar(s, roof(p->p, 1.25f), end, .105f, tint[HOOK]);
        part(s, "aura", end, 0, .32f, tint[HOOK]);
    }
    if (p->shot.land && p->shot.land + 24 > t) {
        float f = lc_clamp(1 - (p->shot.land - t) / 69.f, 0, 1);
        for (int k = 0; k < 3; k++) {
            LcXZ q = p->shot.target[k];
            LcVec end = road(q.x, .15f, q.z);
            if (f < 1) {
                LcVec at = lc_vadd(lc_vmul(p->shot.origin, 1 - f), lc_vmul(end, f));
                at.y += 96 * f * (1 - f);
                LcVec d = lc_vsub(end, p->shot.origin);
                d.y += 96 * (1 - 2 * f);
                d = lc_vunit(d);
                bar(s, at, lc_vsub(at, lc_vmul(d, 2.2f)), .37f, tint[MISSILE]);
                bar(s, lc_vsub(at, lc_vmul(d, 2.2f)), lc_vsub(at, lc_vmul(d, 5.5f)), .23f, GOLD);
            }
            float radius = f < 1 ? 2.75f : 1 + 4 * (t - p->shot.land) / 24.f;
            part(s, "ring", end, 0, radius, tint[MISSILE]);
            if (f == 1) {
                part(s, "aura", end, 0, radius, GOLD);
            }
        }
    }
}
static const float shape[][7][2] = {
    [FIELD] = {{0, .55f}, {.52f, .33f}, {.4f, -.23f}, {0, -.57f}, {-.4f, -.23f}, {-.52f, .33f}, {0, .55f}},
    [JUMP] = {{0, -.5f}, {0, .5f}, {-.46f, 0}, {0, .5f}, {.46f, 0}},
    [GHOST] =
        {{-.45f, -.48f}, {-.45f, .22f}, {0, .53f}, {.45f, .22f}, {.45f, -.48f}, {0, -.2f}, {-.45f, -.48f}},
    [MISSILE] = {{-.48f, -.48f}, {.11f, .4f}, {.5f, .49f}, {.43f, .09f}, {-.48f, -.48f}},
    [HOOK] = {{-.22f, .53f}, {.14f, .41f}, {0, .23f}, {0, -.5f}, {.43f, -.25f}, {.43f, .04f}}};
static const int segments[] = {0, 7, 5, 7, 5, 6};
static void icon(LcScene *s, LcVec p, float yaw, int kind) {
    unsigned c = tint[kind];
    part(s, "hoop", p, yaw, .89f, c);
    for (int k = 1; k < segments[kind]; k++) {
        LcVec a = lc_vadd(p, local((LcVec){shape[kind][k - 1][0], shape[kind][k - 1][1], 0}, -yaw));
        LcVec b = lc_vadd(p, local((LcVec){shape[kind][k][0], shape[kind][k][1], 0}, -yaw));
        bar(s, a, b, .115f, c);
    }
}
static void course(const Race *g, LcScene *s) {
    float z = g->car[0].p.z;
    LcVec sun = lc_vadd(g->eye, lc_vmul(forward(z + 140), 1500));
    sun.y += 222;
    // Warm band at the horizon, with a tighter corona over the striped disc.
    lc_halo(s, small(sun), (LcVec){162, 69, 79}, 0xff4024, .004f);
    lc_halo(s, small(sun), (LcVec){68, 68, 50}, 0xffb22f, .007f);
    part(s, "sun", sun, -heading(z + 140), .94f, 0xffffff);
    part(s, "sun_bands", sun, -heading(z + 140), .92f, 0xffffff);
    part(s, "peaks", (LcVec){0}, 0, 1, 0xffffff);
    part(s, "highway", (LcVec){0}, 0, 1, 0xffffff);
    part(s, "floor", (LcVec){0, 0, floorf(g->eye.z / 12) * 12}, 0, 1, 0xffffff);
    // Draw only the visible road cells. Fade well before the row spacing
    // reaches a pixel and raise them enough to avoid coplanar depth flicker.
    for (int j = -1; j < 12; j++) {
        float d = floorf(z / 12) * 12 + j * 12;
        float alpha = lc_smooth((134 - (d - z)) / 85);
        if (alpha <= 0) {
            continue;
        }
        unsigned ink = 0x301d46 + (unsigned)(44 * alpha) * 256 + (unsigned)(40 * alpha);
        float span = width(d);
        bar(s, road(-span, .044f, d), road(span, .044f, d), .085f, ink);
        for (int k = -1; k <= 1; k++) {
            if (fabsf(k * 12.f) < span) {
                bar(s, road(k * 12, .044f, d), road(k * 12, .044f, d + 12), .052f, ink);
            }
        }
    }
    if (z > FINISH - 1050) {
        for (int side = -1; side <= 1; side += 2) {
            bar(s, road(8.8f * side, 0, FINISH), road(8.8f * side, 8, FINISH), .25f, PINK);
        }
        bar(s, road(-8.9f, 8, FINISH), road(8.9f, 8, FINISH), .3f, PINK);
        for (int j = 0; j < 20; j++) {
            LcVec p = small(road(-7.6f + .8f * j, .045f, FINISH + 1.5f * (j % 2)));
            lc_box(s, p.x, p.y, p.z, scale * .8f, scale * .025f, scale * 1.5f, 0xc6f5ff);
        }
    }
    if (g->clean) {
        return;
    }
    for (int j = 0; j < g->hazards; j++) {
        const Danger *d = g->hazard + j;
        if (!d->gone && d->at.z >= z - 25 && d->at.z < z + 325) {
            part(s, d->ice ? "ice" : "rock", road(d->at.x, 0, d->at.z), -heading(d->at.z), 1, 0xffffff);
        }
    }
    for (int j = 0; j < g->orbs; j++) {
        Orb o = g->orb[j];
        if (o.ready > g->t || o.at.z < z - 24 || o.at.z > z + 255) {
            continue;
        }
        icon(s, road(o.at.x, 1 + .16f * sinf(j + g->t * .06f), o.at.z), -heading(z), o.kind);
    }
}
static void aim(const Race *g, LcScene *s) {
    const Car *p = g->car;
    if (!g->aiming || !g->aimOK) {
        return;
    }
    if (g->aiming == HOOK) {
        LcVec start = roof(p->p, 1.25f);
        for (int k = 0; k < 80; k += 3) {
            bar(s, lc_vadd(start, lc_vmul(g->aim, k)), lc_vadd(start, lc_vmul(g->aim, k + 1.48f)), .05f,
                0x5285a5);
        }
    } else {
        for (int k = 0; k < 3; k++) {
            LcXZ q = target(lc_xz(p->p), g->target, k);
            part(s, "ring", road(q.x, .09f, q.z), 0, 2.75f, tint[MISSILE]);
        }
    }
}
static void hud(const Race *g, const LcRound *r, LcCanvas *c) {
    const Car *p = g->car;
    lc_panel(c, 23, 22, 205, 111, 6, 0x0b061a, 218);
    if (r->practice) {
        lc_text(c, 38, 33, 172, 18, CYAN, "PRACTICE   %.2f s", g->t / 60.);
    } else if (p->finish) {
        lc_text(c, 38, 33, 172, 19, GOLD, "%.2f s", p->finish);
    } else {
        lc_text(c, 38, 33, 180, 25, CYAN, "%d / %d", p->rank, g->n);
    }
    lc_text(c, 38, 64, 150, 21, 0xfff1ff, "%d KM/H", (int)roundf(p->speed * 3.6f));
    float f = lc_clamp(p->p.z / FINISH, 0, 1);
    lc_text(c, 38, 96, 165, 14, 0xafc6e3, "COURSE   %.1f%%", 100 * f);
    lc_panel(c, 38, 118, 168, 3, 0, 0x483254, 255);
    lc_panel(c, 38, 118, 168 * f, 3, 0, PINK, 255);
    if (r->practice) {
        lc_text(c, 28, 147, 274, 15, 0xe6eaff, "Space   %s hazards and pickups",
                g->clean ? "Enable" : "Disable");
    } else {
        lc_text(c, 166, 35, 52, 19, 0xfffaff, "%02d", (DEADLINE - g->t + 59) / 60);
    }
    if (p->finish) {
        lc_text(c, 453, 550, 428, 21, CYAN, "Waiting for the remaining racers");
        return;
    }
    const int order[] = {MISSILE, HOOK, JUMP, FIELD, GHOST};
    int y = 677;
    for (int j = -1; j < 5; j++) {
        int k = j < 0 ? g->aiming : order[j];
        if (!k || (j >= 0 && k == g->aiming)) {
            continue;
        }
        bool flight = k == HOOK && p->cable.flying;
        if (p->end[k] <= g->t && !flight) {
            continue;
        }
        unsigned col = tint[k];
        bool primary = y == 677;
        if (primary) {
            lc_panel(c, 858, y - 81, 105, 103, 5, 0x0b061a, 225);
            lc_panel(c, 870, y - 69, 79, 79, 39, col, 255);
            lc_panel(c, 873, y - 66, 73, 73, 36, 0x120d24, 255);
            for (int l = 1; l < segments[k]; l++) {
                const float *a = shape[k][l - 1], *b = shape[k][l];
                lc_line(c, 910 + 45 * a[0], y - 30 - 45 * a[1], 910 + 45 * b[0], y - 30 - 45 * b[1], 4, col,
                        255);
            }
        }
        lc_panel(c, 960, y - (primary ? 81 : 13), 290, primary ? 103 : 44, 5, 0x0b061a, 225);
        lc_panel(c, 960, y - (primary ? 81 : 13), 4, primary ? 103 : 44, 0, col, 255);
        lc_text(c, 978, y - (primary ? 69 : 3), 202, primary ? 20 : 16, col, "%s", powerName[k]);
        if (flight) {
            lc_text(c, primary ? 978 : 1160, y - (primary ? 34 : 3), 85, 14, col, "IN FLIGHT");
        } else {
            lc_text(c, 1193, y - (primary ? 68 : 3), 49, 16, col, "%.1fs", (p->end[k] - g->t) / 60.f);
            if (primary) {
                const char *label = k == HOOK      ? (p->tries == 2 ? "RMB    2 TRIES" : "RMB    LAST TRY")
                                    : k == MISSILE ? "LMB    AIM AND RELEASE"
                                    : k == JUMP    ? "LAND ON A ROOF"
                                    : k == GHOST   ? "PHASING"
                                                   : "SHOVE ON CONTACT";
                if (k == HOOK && p->rearm > g->t) {
                    lc_text(c, 978, y - 33, 247, 15, col, "READY IN %.2f s", (p->rearm - g->t) / 60.f);
                } else {
                    lc_text(c, 978, y - 33, 260, 15, 0xffffff, "%s", label);
                }
                lc_panel(c, 978, y + 3,
                         250 * (p->end[k] - g->t) /
                             (k == GHOST  ? 360.f
                              : k == JUMP ? p->end[k] - p->air
                                          : 600.f),
                         4, 1, col, 255);
            }
        }
        y -= primary ? 116 : 49;
    }
    if (p->ice > g->t) {
        lc_text(c, 546, 558, 230, 20, CYAN, "BLACK ICE    %.1f s", (p->ice - g->t) / 60.f);
    }
    if (!r->practice) {
        lc_text(c, 28, 675, 652, 15, 0xd6c3ec,
                "A / D    STEER      S    BRAKE      LEFT CLICK    FIRE OR HONK      RIGHT CLICK    HOOK");
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Race *g = data;
    s->boardView = s->blackStage = s->minimalHud = true;
    s->boardLight = 1.31f;
    lc_bloom(s, .23f, 1.32f);

    lc_heading(s, "Outrace the Sun");
    lc_look_at(s, small(g->eye), small(g->look), g->fov);
    for (int j = 0; j < g->n; j++) {
        if (fabsf(g->car[j].p.z - g->car[0].p.z) < 300) {
            car(g, r, s, j);
        }
    }
    course(g, s);
    aim(g, s);
    for (int j = 0; j < g->n; j++) {
        devices(s, g, j);
    }
    hud(g, r, &s->canvas);
}
