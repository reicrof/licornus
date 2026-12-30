#pragma once
static void court(LcScene *s, float bass) {
    lc_ion_stage(s, bass);
    float gain = 4 + bass * 4;
    lc_prop(s, "floor", 0, 0, 0, 0, 1, 0x201d36);
    lc_prop(s, "core", 0, 0, 0, 0, 1, 0x111225);
    lc_prop(s, "dome", 0, 0, 0, 0, 1, 0x171025);
    lc_ion_trim(s, "seams", (LcVec){0}, 0, 1, 0x9528f9, gain);
    lc_ion_trim(s, "ribs", (LcVec){0}, 0, 1, 0x9037ff, gain * .72f);
    for (int i = 0; i < 8; i++) {
        float angle = i * LC_PI / 4;
        LcXZ v = lc_mul(lc_forward(angle), 18.25f);
        lc_prop(s, "perimeter", v.x, 2.5f, v.z, angle, 1, 0x212532);
    }
    static const unsigned colors[] = {0x03cdec, 0xffbe1c, 0xf72a91, 0x4de43a};
    for (int i = 0; i < 24; i++) {
        char name[16];
        snprintf(name, sizeof name, "step%d", 1 + i % 6);
        LcVec v = block_center(blocks[i]);
        lc_prop(s, name, v.x, v.y, v.z, 0, 1, lc_ion_glow(colors[i / 6], .35f));
        if (!(i % 6)) {
            snprintf(name, sizeof name, "edge%d", i / 6);
            lc_ion_trim(s, name, (LcVec){0}, 0, 1, colors[i / 6], gain * 1.75f);
            lc_ion_light(s, lc_vadd(v, (LcVec){0, 3.2f, 0}), colors[i / 6], 55 + 60 * bass, 11);
        }
    }
}
static void show_player(const Runner *b, const LcRound *r, LcScene *s, unsigned i) {
    if (b->dead) {
        return;
    }
    float time = r->time, speed = lc_length(b->speed);
    const char *stride = speed > 6 ? "run" : speed > .1f ? "walk" : "idle";
    const char *clip = stride;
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
    } else if (b->charging) {
        clip = "windup";
        time = fminf(.99f, b->charge * 3);
    }
    float yaw = LC_PI - b->yaw;
    bool action = !b->roll && !b->flip && (b->guard || b->charging || b->thrown);
    lc_actor(s, i, b->p.x, b->p.y, b->p.z, yaw, action ? stride : clip, action ? r->time : time);
    if (action) {
        float weight = b->thrown ? lc_smooth(lc_clamp(b->thrown / 6.f, 0, 1)) : 1;
        lc_upper_body(s, i, clip, time, weight);
    }
    s->actor[i].scale=1.1f;
    const Disc *d = &b->disc;
    if (b->protect) {
        lc_ion_trim(s, "shell", middle(b), r->time, 1.25f, 0x79baff, 3);
    }
    if (b->shield) {
        float m = morph(b);
        LcVec p = shield_center(b);
        if (lc_prop(s, m > .25f ? "shell" : "lattice", p.x, p.y, p.z, yaw,
                    (.65f + .45f * m) * b->shield / 12, b->flash ? 0xffffff : r->color[i])) {
            lc_prop_gain(s, b->flash ? 14 : 4);
            s->propTilt[s->props - 1] = -b->pitch;
            float size = (.65f + .45f * m) * b->shield / 12;
            if (lc_prop(s, "rim", p.x, p.y, p.z, yaw, size, b->flash ? 0xffffff : r->color[i])) {
                lc_prop_gain(s, 11);
                s->propTilt[s->props - 1] = -b->pitch;
            }
            lc_ion_light(s, p, r->color[i], b->flash ? 10 : 2, 3);
        }
    }
    if (d->stage == HELD) {
        lc_ion_wrist(s, i, .46f, r->color[i]);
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
                               lc_ion_glow(r->color[d->ink], 1.4f - .07f * k));
                    lc_emission(s, 4.6f);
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
    lc_panel(c, 26, 23, 254, 73, 12, 0x0b0b1c, 220);
    lc_text(c, 43, 35, 116, 13, 0x9eb0cf, "SCORE");
    lc_text(c, 43, 51, 116, 27, 0xfffffe, "%.1f", p->halves * .5f);
    lc_panel(c, 151, 39, 1, 41, 0, 0x69738a, 102);
    lc_text(c, 176, 35, 96, 13, 0x9eb0cf, "KILLS");
    lc_text(c, 176, 51, 96, 27, 0xffffff, "%d", p->kills);
    lc_panel(c, 26, 575, 268, 117, 12, 0x0b0b1c, 221);
    gauge(c, 626, "Shield", p->battery, 0x70efff);
    gauge(c, 654, "Charge", p->charge, color);
    if (d->stage == SPENT) {
        lc_text(c, 47, 592, 224, 16, 0xffac7b, "Disc returns in %.1f s", d->delay / 60.f);
    } else {
        lc_text(c, 47, 592, 220, 16, d->blocked ? 0xff866f : color, "%s",
                d->blocked         ? "Recall blocked"
                : d->pulling       ? "Returning"
                : d->stage == REST ? "Grounded"
                : d->stage == AIR  ? "In flight"
                : p->committed     ? "Releasing"
                : p->charging      ? "Charging"
                                   : "Disc ready");
    }
    lc_panel(c, 588, 22, 104, 42, 7, 0x0c1020, 214);
    int left = (int)ceilf(fmaxf(0, 90 - r->time));
    lc_center(c, 588, 29, 104, 24, left <= 10 ? 0xff8466 : 0xffffff, "%d:%02d", left / 60, left % 60);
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
            float radius = .12f + 2.9f * (1 - (1 - t) * (1 - t));
            lc_ion_light(s, f.p, f.color, 65 * (1 - t) * (1 - t), 7);
            float size = .45f + 1.7f * t;
            lc_halo(s, f.p, (LcVec){size, size, size}, f.color, 1.9f * (1 - t) * (1 - t));
            if (lc_event_now(r, f.tick)) {
                lc_emit(s, f.p, f.color, f.tick + i,
                        (LcParticles){.velocity = {0, 1, 0},
                                      .life = .56f,
                                      .radius = .084f,
                                      .endRadius = .006f,
                                      .spread = 7,
                                      .gravity = 5,
                                      .opacity = .93f,
                                      .count = 84});
            }
            if (lc_prop(s, "rim", f.p.x, f.p.y, f.p.z, 0, radius, f.color)) {
                s->propTilt[s->props - 1] = LC_PI * .5f;
                lc_prop_gain(s, 12 * (1 - t));
            }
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
