#pragma once
static unsigned glow(unsigned rgb, float level) {
    unsigned c = 0;
    for (int k = 0; k < 24; k += 8) {
        c |= (unsigned)lc_clamp(((rgb >> k) & 255) * level, 0, 255) << k;
    }
    return c;
}
static void court(LcScene *s, float bass) {
    s->night = true;
    s->minimalHud = true;
    float gain = .68f + bass * .89f;
    lc_prop(s, "floor", 0, 0, 0, 0, 1, 0x414250);
    lc_prop(s, "core", 0, 0, 0, 0, 1, 0x242530);
    lc_prop(s, "dome", 0, 0, 0, 0, 1, 0x131722);
    lc_prop(s, "seams", 0, 0, 0, 0, 1, glow(0x8221cd, gain));
    lc_prop(s, "ribs", 0, 0, 0, 0, 1, glow(0x592ed9, gain));
    for (int i = 0; i < 8; i++) {
        float angle = i * LC_PI / 4;
        LcXZ v = lc_mul(lc_forward(angle), 18.25f);
        lc_prop(s, "perimeter", v.x, 2.5f, v.z, angle, 1, 0x212532);
    }
    static const unsigned colors[] = {0x1fa1be, 0xb6a41f, 0xbc258e, 0x40bc2d};
    for (int i = 0; i < 24; i++) {
        char name[16];
        snprintf(name, sizeof name, "step%d", 1 + i % 6);
        LcVec v = block_center(blocks[i]);
        lc_prop(s, name, v.x, v.y, v.z, 0, 1, colors[i / 6]);
        if (!(i % 6)) {
            snprintf(name, sizeof name, "edge%d", i / 6);
            lc_prop(s, name, 0, 0, 0, 0, 1, glow(colors[i / 6], gain + .47f));
        }
    }
}
static void show_player(const Runner *b, const LcRound *r, LcScene *s, unsigned i) {
    if (b->dead) {
        return;
    }
    float time = r->time, speed = lc_length(b->speed);
    const char *clip = speed > 6 ? "run" : speed > .1f ? "walk" : "idle";
    if (b->roll) {
        clip = b->rollSign < 0 ? "cartwheel_l" : "cartwheel_r";
        time = .6f - b->roll / 60.f;
    } else if (b->flip) {
        clip = "forward_flip";
        time = .55f - b->flip / 60.f;
    } else if (b->thrown) {
        clip = "serve";
        time = .45f - b->thrown / 60.f;
    } else if (b->guard) {
        clip = "guard";
        time = 0;
    } else if (b->charging && speed < 1) {
        clip = "windup";
        time = fminf(.99f, b->charge * 3);
    }
    float yaw = LC_PI - b->yaw;
    lc_actor(s, i, b->p.x, b->p.y, b->p.z, yaw, clip, time);
    s->actor[i].scale=1.1f;
    const Disc *d = &b->disc;
    if (b->protect) {
        lc_prop(s, "shell", b->p.x, b->p.y + .9f, b->p.z, 2 * r->time, 1.25f, 0x9fdfff);
    }
    if (b->shield) {
        float m = morph(b);
        LcVec p = shield_center(b);
        if (lc_prop(s, m > .25f ? "shell" : "lattice", p.x, p.y, p.z, yaw,
                    (.65f + .45f * m) * b->shield / 12, b->flash ? 0xffffff : r->color[i])) {
            s->propTilt[s->props - 1] = -b->pitch;
        }
    }
    if (d->stage == HELD) {
        for (int j = 0; j < 2; j++) {
            lc_attach(s, i, "RightHand", j ? "disc1" : "disc0", (LcVec){.06f, 0, .12f}, 0, .46f,
                      j ? r->color[i] : 0xadb4cd);
        }
        if (b->charge >= .995f && r->tick % 7 == 0) {
            lc_burst(s, LC_SPARK, d->p.x, d->p.y, d->p.z, r->color[i], r->tick + i);
        }
    } else if (d->stage != SPENT) {
        lc_ion_disc(s, d->p, r->time * 15, .72f, r->color[d->ink]);
        if (d->stage == AIR) {
            LcVec tip = d->p;
            for (unsigned k = 0; k < TRAIL && k < d->history; k++) {
                LcVec at = d->trail[(d->history - 1 - k) % TRAIL];
                if (lc_vlength(lc_vsub(tip, at)) > .001f) {
                    lc_segment(s, tip, at, .061f * (TRAIL - k) / TRAIL,
                               glow(r->color[d->ink], 1.4f - .07f * k));
                }
                tip = at;
            }
        }
    }
}
static void camera(const Arena *a, LcScene *s, float extra) {
    const Runner *p = a->runner + a->watch;
    if (a->runner->dead > RESPAWN - 132) {
        lc_orbit(s, middle(a->runner), a->runner->yaw + .007f * (RESPAWN - a->runner->dead), -.47f, 4,
                 68 * LC_PI / 180);
        return;
    }
    LcVec anchor = lc_vadd(p->p, (LcVec){0, 1.45f, 0});
    float pitch = p->pitch - extra * .39f;
    LcVec back = lc_vmul(lc_aim(p->yaw, pitch), -1);
    float distance = 4 + extra * 6;
    Contact h = cast(anchor, lc_vmul(back, distance), .18f);
    if (h.t <= 1) {
        distance = fmaxf(.35f, h.t * distance - .08f);
    }
    lc_orbit(s, anchor, p->yaw, pitch, distance, 70 * LC_PI / 180);
    if (distance < 1) {
        s->actor[a->watch].scale = 0;
    }
}
static void gauge(LcCanvas *c, float y, const char *title, float t, unsigned color) {
    lc_text(c, 48, y, 97, 15, 0xbad0ee, "%s", title);
    lc_panel(c, 130, y + 5, 145, 7, 3, 0x344066, 255);
    lc_panel(c, 130, y + 5, 145 * t, 7, 3, color, 255);
}
static void hud(const Arena *a, const LcRound *r, LcScene *s) {
    LcCanvas *c = &s->canvas;
    const Runner *p = a->runner + a->watch;
    const Disc *d = &p->disc;
    unsigned color = r->color[a->watch];
    lc_panel(c, 28, 24, 267, 142, 8, 0x0c1020, 228);
    lc_panel(c, 28, 24, 5, 142, 2, color, 255);
    lc_text(c, 47, 40, 138, 20, 0xffffff, "%.1f pts", p->halves * .5f);
    lc_text(c, 188, 40, 94, 18, 0xbad0ee, "%d kills", p->kills);
    gauge(c, 75, "Shield", p->battery, 0x53d7fd);
    gauge(c, 102, "Charge", p->charge, color);
    if (d->stage == SPENT) {
        lc_text(c, 47, 130, 224, 16, 0xffac7b, "Disc returns in %.1f s", d->delay / 60.f);
    } else {
        lc_text(c, 47, 130, 220, 16, d->blocked ? 0xff866f : color, "%s",
                d->blocked         ? "Recall blocked"
                : d->pulling       ? "Returning"
                : d->stage == REST ? "Grounded"
                : d->stage == AIR  ? "In flight"
                : p->committed     ? "Releasing"
                : p->charging      ? "Charging"
                                   : "Disc ready");
    }
    lc_panel(c, 588, 22, 104, 42, 7, 0x0c1020, 214);
    lc_text(c, 616, 30, 76, 23, 0xffffff, "%.0f s", ceilf(fmaxf(0, 90 - r->time)));
    if (a->runner->dead) {
        lc_panel(c, 500, 600, 280, 66, 8, 0x0c1020, 229);
        lc_text(c, 520, 611, 248, 18, 0xffbf64, "Return in %.1f seconds", a->runner->dead / 60.f);
        if (a->watch) {
            lc_name(c, 520, 637, 237, 16, color, a->watch);
        }
    } else {
        lc_panel(c, 634, 354, 12, 12, 6, 0x070712, 187);
        lc_panel(c, 636, 356, 8, 8, 4, p->charge >= .99f ? color : 0xffffff, 252);
        if (p->charging) {
            lc_panel(c, 571, 383, 138, 9, 3, 0x111425, 240);
            lc_panel(c, 574, 386, 132 * p->charge, 3, 1, color, 255);
        }
    }
    if (a->last) {
        lc_text(c, 621, 290, 102, 26, a->delta > 0 ? 0x76ffcd : 0xff7660, "%+.1f", .5f * a->delta);
    }
}
static void finale(const Arena *a, const LcRound *r, LcScene *s) {
    unsigned total = 0, who[LC_PLAYERS];
    for (unsigned k = 0; k < r->count; k++) {
        if (a->leaders & (1u << k)) {
            who[total++] = k;
        }
    }
    float t = 6 + (total - 1) * 2 - a->finale / 60.f;
    int pick = (int)lc_clamp((t - 2) / 2, 0, total - 1);
    unsigned k = who[pick];
    lc_actor(s, k, 0, .02f, 0, 0, t < 2 ? "idle" : "victory", t);
    lc_orbit(s, (LcVec){0, .97f, 0}, sinf(t) * .22f, -.055f, 2.45f + 2.4f * (1 - lc_smooth(t * .5f)), .94f);
    lc_panel(&s->canvas, 494, 574, 292, 84, 6, 0x070918, 225);
    lc_name(&s->canvas, 532, 592, 235, 22, r->color[k], k);
    lc_text(&s->canvas, 532, 623, 215, 18, 0xffffff, "%.1f points", a->runner[k].halves * .5f);
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Arena *a = data;
    court(s, a->bass);
    if (a->finale || a->leaders) {
        finale(a, r, s);
        return;
    }
    for (unsigned k = 0; k < r->count; k++) {
        show_player(&a->runner[k], r, s, k);
    }
    for (int i = 0; i < 24; i++) {
        struct Flash f = a->glow[i];
        if (!f.tick) {
            continue;
        }
        if (lc_event_now(r, f.tick)) {
            lc_burst(s, f.blast ? LC_BLAST : LC_SPARK, f.p.x, f.p.y, f.p.z, f.color, f.tick + i);
        }
        if (f.blast && r->tick - f.tick < 24) {
            float t = (r->tick - f.tick) / 24.f;
            lc_prop(s, "shell", f.p.x, f.p.y, f.p.z, 2 * t, .12f + 2.9f * lc_smooth(t),
                    glow(f.color, 1.4f - t));
        }
    }
    camera(a, s, 0);
    hud(a, r, s);
}
static LcPregameTiming intro_timing(const LcPregameContext *ctx) {
    (void)ctx;
    return (LcPregameTiming){4, 0, 1, 0};
}
static void intro_draw(const void *data, const LcPregameContext *ctx, const LcPresentationTime *time,
                       LcScene *s, LcPresentationOverlay *overlay) {
    (void)overlay;
    (void)data;
    LcRound r = lc_pregame_round(ctx);
    Arena a;
    initialize(&a, &r, NULL);
    court(s, .3f);
    for (unsigned i = 0; i < r.count; i++) {
        show_player(&a.runner[i], &r, s, i);
    }
    camera(&a, s, ctx->reduced_motion ? 0 : 1 - lc_smooth(time->elapsed / 4));
}
