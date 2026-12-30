#pragma once
static void stadium(LcScene *s) {
    s->night = s->blackStage = s->minimalHud = true;
    lc_heading(s, "Neon Rash");
    lc_sunlight(s, (LcVec){-.3f, -1, .35f}, (LcVec){.73f, .74f, .88f}, (LcVec){.7f, .72f, .88f});
    lc_prop(s, "vault", 0, 0, 0, 0, 1, 0x100c1e);
    lc_prop(s, "ribs", 0, 0, 0, 0, 1, 0x8935e8);
    lc_box(s, 0, -.15f, 0, 195, .3f, 195, 0x130f1d);
    lc_grid(s, 192, 10, .095f, .042f, 0x9518e8, 0x9518e8);
    lc_prop(s, "rim", 0, 0, 0, 0, 1, 0xc651ff);
    for (int i = 0; i < RAMPS; i++) {
        float yaw = ramp_angle(i);
        V center = lc_add(ramp(i), lc_mul(lc_forward(yaw), 3.5f));
        lc_prop(s, "ramp", center.x, 0, center.z, yaw, 1, 0x302645);
        lc_prop(s, "left", center.x, 0, center.z, yaw, 1, 0x0cffff);
        lc_prop(s, "right", center.x, 0, center.z, yaw, 1, 0x0cffff);
    }
}
static void dash(LcCanvas *c, float x, float y, float width, const char *name, float k, unsigned color) {
    lc_panel(c, x, y, width, 54, 4, 0x0c0a21, 228);
    lc_text(c, x + 15, y + 8, width - 86, 15, 0xdcdcfb, "%s", name);
    lc_text(c, x + width - 66, y + 8, 60, 15, color, "%.0f%%", 100 * k);
    lc_panel(c, x + 15, y + 36, width - 30, 5, 1, 0x3a3150, 255);
    lc_panel(c, x + 15, y + 36, (width - 30) * k, 5, 1, color, 255);
}
static void hud(const Arena *a, const LcRound *r, LcScene *s) {
    const Rider *p = a->riders + a->watch;
    unsigned alive = 0;
    for (unsigned i = 0; i < r->count; i++) {
        alive += a->riders[i].hp < 3;
    }
    LcCanvas *c = &s->canvas;
    lc_panel(c, 23, 22, 221, 76, 4, 0x090821, 218);
    lc_text(c, 39, 35, 120, 19, 0xf4f0ff, "BIKE");
    lc_text(c, 137, 37, 98, 15, 0xc8bfff, "%u LEFT", alive);
    for (int i = 0; i < 3; i++) {
        lc_panel(c, 39 + 64 * i, 71, 59, 10, 1,
                 i < 3 - p->hp ? (p->hp == 2 ? 0xff436c : 0x51e9ff) : 0x483650, 255);
    }
    int sec = (int)ceilf(90 - r->time);
    lc_panel(c, 538, 23, 204, 48, 4, 0x0b0821, 222);
    if (sec > 0) {
        lc_center(c, 538, 31, 204, 24, 0xebeeff, "%d:%02d", sec / 60, sec % 60);
    } else {
        lc_center(c, 538, 36, 204, 16, 0xff5087, "SUDDEN DEATH");
    }
    dash(c, 27, 631, 255, p->lifting ? "LIFT" : "BOOST", p->energy, 0x51e9ff);
    dash(c, 998, 631, 255, p->guard ? "GUARD" : "SHIELD", p->battery, 0xcf7dff);
    if (a->watch) {
        lc_center(c, 440, 589, 400, 15, 0xccbbff, "SPECTATING    /    SPACE TO SWITCH");
        lc_center_name(c, 440, 618, 400, 25, r->color[a->watch], a->watch);
    } else {
        if (p->charge > 0) {
            dash(c, 511, 631, 258, "CHARGE", p->charge, 0xffc24e);
            LcVec end = lc_vadd(hand(p), lc_vmul(sight(p), 16));
            lc_segment(s, hand(p), end, .027f, r->color[0]);
            float x, y;
            if (lc_project(s, end, &x, &y)) {
                lc_reticle(s, x / 1280, y / 720);
            }
        } else if (p->disc.active || p->respawn > 0) {
            lc_panel(c, 526, 640, 228, 40, 3, 0x090821, 219);
            if (p->respawn > 0) {
                lc_center(c, 526, 650, 228, 16, 0xc5c1ed, "REBUILD    %.1f", p->respawn);
            } else {
                lc_center(c, 526, 650, 228, 16, p->disc.blocked ? 0xff4c61 : 0xe2dcff, "%s",
                          p->disc.blocked   ? "RECALL BLOCKED"
                          : p->disc.pulling ? "RECALLING"
                                            : "DISC IN FLIGHT");
            }
        }
        if (p->hitFlash > 0) {
            lc_panel(c, 0, 0, 1280, 6, 0, 0xff214d, (int)(p->hitFlash * 1000));
        }
    }
}
static void rider(const LcRound *r, LcScene *s, unsigned i, const Rider *p) {
    unsigned color = r->color[i];
    V v = p->pos;
    float y = p->height;
    if (p->hp >= 3) {
        if (r->time - p->rideEnd < .06f) {
            lc_burst(s, LC_BLAST, v.x, y + .67f, v.z, color, i + 3);
        }
        return;
    }
    unsigned first = s->props;
    bike(s, r, i, v, y, p->heading, p->thrown, p->charge);
    s->actorPitch[i] = -p->slope;
    for (unsigned j = first; j < s->props; j++) {
        s->propTilt[j] = -p->slope;
    }
    if (p->raise > 0) {
        lc_prop(s, "guard", v.x, y, v.z, p->heading, p->raise, p->spark > 0 ? 0xffffff : 0x64fcff);
    }
    if (!p->disc.active && !p->respawn) {
        lc_ion_wrist(s, i, .48f, color);
    }
    if ((p->boost || p->lifting) && !(r->tick % 4)) {
        V tail = lc_sub(v, lc_mul(lc_forward(p->heading), 1.15f));
        lc_burst(s, LC_SPARK, tail.x, y + .34f, tail.z, color, r->tick + i);
    }
    if (p->hitFlash > .19f || p->spark > .09f) {
        lc_burst(s, LC_SPARK, v.x, y + .97f, v.z, 0xffcd70, r->tick + i);
    }
}
static void walls(const Arena *a, const LcRound *r, LcScene *s) {
    const Rider *watch = a->riders + a->watch;
    for (int pass = 0; pass < 2; pass++) {
        for (unsigned i = 0; i < r->count; i++) {
            const Rider *p = a->riders + i;
            V top = p->pos;
            float y = p->height;
            for (int j = p->head - 1; j >= p->tail && s->boxes + 2 < LC_BOXES; j--) {
                const Wall *w = p->wall + j % SEGMENTS;
                float d = lc_dist(w->b, watch->pos);
                bool local = d < 33;
                // The court walls are opaque. Clip foreground pieces that would
                // cover the watched bike as the player orbits the camera.
                bool occludes = d < 10 && lc_segment_gap(lc_xz(s->eye), watch->pos, w->a, top) < .44f;
                if (local == (pass == 0) && d < 115 && !occludes &&
                    (i != a->watch || d > 6 || r->time - w->birth > .4f)) {
                    float faded = lc_smooth((8 - fminf(r->time, 90) + w->birth) / .3f);
                    unsigned hue = r->color[i];
                    if (lc_dist(top, w->a) > 4.9f) {
                        top = w->b;
                    }
                    lc_beam(s, w->a.x, w->a.z, top.x, top.z, w->y + .675f, .057f, 1.35f,
                            lc_ion_glow(hue, .59f * faded));
                    if (local) {
                        lc_segment(s, lc_xyz(w->a, 1.35f + w->y), lc_xyz(top, 1.35f + y), .092f,
                                   lc_ion_glow(hue, 1.52f * faded));
                    }
                }
                top = w->a;
                y = w->y;
            }
        }
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Arena *a = data;
    const Rider *p = a->riders + a->watch;
    stadium(s);
    float angle = p->heading + (a->watch ? a->orbit : p->aim);
    LcVec forward = lc_aim(LC_PI - angle, a->watch ? a->pitch : p->pitch);
    LcVec focus = lc_xyz(lc_add(p->pos, lc_mul(flank(lc_forward(angle)), .75f)), p->height + 1.35f);
    LcVec eye = lc_vsub(focus, lc_vmul(forward, 6));
    if (a->transition > 0) {
        float t = lc_smooth(1 - a->transition / .55f);
        eye = lc_vlerp(a->oldEye, eye, t);
        forward = lc_vlerp(a->oldForward, forward, t);
    }
    V planar = lc_limit(lc_xz(eye), 95.55f);
    eye = lc_xyz(planar, fmaxf(ground(planar) + .3f, eye.y));
    lc_look_at(s, eye, lc_vadd(eye, forward), LC_PI / 3);
    for (unsigned i = 0; i < r->count; i++) {
        const Rider *q = a->riders + i;
        rider(r, s, i, q);
        if (q->disc.active) {
            unsigned k = q->disc.credit ? q->disc.credit - 1 : i;
            lc_ion_disc(s, position(&q->disc), r->time * 7, 1, r->color[k]);
            lc_segment(s, position(&q->disc),
                       lc_vsub(position(&q->disc), lc_vmul(velocity(&q->disc), .07f)), .051f, r->color[k]);
        }
        float x, y;
        if (i != a->watch && q->hp < 3 && lc_project(s, lc_xyz(q->pos, q->height + 2.35f), &x, &y) &&
            y > 88 && y < 606) {
            lc_center_name(&s->canvas, x - 53, y - 19, 106, 14, r->color[i], i);
        }
    }
    if (a->blast > 0) {
        lc_burst(s, LC_BLAST, a->center.x, a->blastY, a->center.z, 0xff9842, r->tick);
        lc_band(s, lc_xyz(a->center, a->blastY), 3 * (1 - a->blast / .24f), .1f, .1f, 0xffb563, 22, 0, 0);
    }
    walls(a, r, s);
    hud(a, r, s);
}
static float interval(unsigned count) { return 1 + fminf(.43f, 2.8f / fmaxf(1, (float)count - 1)); }
static float expansion(unsigned count) { return 2.1f + (count - 1) * interval(count); }
static LcPregameTiming timing(const LcPregameContext *c) {
    return lc_pregame_timing(expansion(c->count) + 2.2f, 0);
}
static void intro(const void *state, const LcPregameContext *c, const LcPresentationTime *time, LcScene *s,
                  LcPresentationOverlay *o) {
    (void)state;
    (void)o;
    LcRound r = lc_pregame_round(c);
    stadium(s);
    float age = time->elapsed, opening = expansion(c->count);
    float t = lc_smooth((age - opening) / 2.2f);
    unsigned current =
        age >= opening ? 0 : (unsigned)lc_clamp((age - .34f) / interval(c->count), 0, c->count - 1);
    float yaw = c->reduced_motion ? 1.9f : 2.51f - (age - .34f - current * interval(c->count)) * .45f;
    if (age >= opening) {
        yaw = 2.25f * (1 - t);
    }
    V angle = lc_forward(yaw + 2 * LC_PI * current / c->count);
    V seat = lc_mul(lc_forward(2 * LC_PI * current / c->count), 89);
    LcVec at = lc_xyz(seat, .95f + .4f * t);
    LcVec eye =
        lc_vadd(at, lc_xyz(lc_add(lc_mul(angle, 3.12f + 2.88f * t), (V){.75f * t, 0}), .44f * (1 - t)));
    lc_look_at(s, eye, lc_vadd(at, (LcVec){.75f * t, 0, 0}), LC_PI / 3);
    for (unsigned i = 0; i < c->count; i++) {
        float a = 2 * LC_PI * i / c->count;
        V where = lc_mul(lc_forward(a), 89);
        bike(s, &r, i, where, 0, a + LC_PI, 0, 0);
    }
    if (age < opening) {
        float width = lc_smooth((age - .34f - current * interval(c->count)) / .24f);
        lc_panel(&s->canvas, 65, 547, 318 * width, 91, 1, 0x080618, 233);
        lc_panel(&s->canvas, 65, 547, 6, 91 * width, 1, r.color[current], 255);
        if (width > .55f) {
            lc_text(&s->canvas, 89, 560, 190, 15, 0xb99be9, "RIDER    %02u / %02u", current + 1, c->count);
            lc_name(&s->canvas, 89, 586, 268, 27, r.color[current], current);
        }
    }
}
