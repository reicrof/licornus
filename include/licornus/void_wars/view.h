#pragma once
#include "space.h"

static void radio_panel(const Sector *g, const LcRound *r, LcCanvas *c) {
    if (g->until <= g->t) {
        return;
    }
    static const char *const phrase[] = {"We've got this. Let's attack!",
                                         "Watch out! We are taking damage!",
                                         "That one hurt. We're not done yet.",
                                         "That's how we do it!",
                                         "Powered up!",
                                         "They're hitting our base. Let's head back!",
                                         "Base below half strength! Get back here!",
                                         "We gave it our best. Make them remember us.",
                                         "Got you. Watch your six next time!",
                                         "Base gone. Ship gone. You got us."};
    int kind = g->quip;
    int mood = kind == ATTACK || kind == ALERT                                   ? 1
               : kind == CRITICAL || kind == LAST || kind == LOST || kind == OUT ? 2
                                                                                 : 0;
    char key[16];
    snprintf(key, sizeof key, "p%d%d", g->voice, mood);
    bool other = g->face != 0;
    float f = lc_clamp((g->until - g->t) / 15.f, 0, 1);
    unsigned color = r->color[g->face];
    lc_panel(c, 16, 590, 1248, 116, 14, color, 221 * f);
    lc_panel(c, 19, 593, 1242, 110, 12, 0x071021, 252 * f);
    lc_image(c, key, other ? 913 + 360 * (1 - f) : 14 - 360 * (1 - f), 185, 353, 518, 255 * f);
    if (f > .45f) {
        float x = other ? 54 : 396;
        lc_name(c, x, 603, 730, 20, color, g->face);
        lc_text(c, x, 638, 760, 26, 0xf7faff, "%s", phrase[kind]);
    }
}
static void pip(LcCanvas *c, LcXZ p, float size, unsigned rgb) {
    lc_panel(c, p.x - size, p.z - size, 2 * size, 2 * size, size, rgb, 255);
}
static void radar(const Sector *g, const LcRound *r, LcCanvas *c) {
    const Pilot *me = g->pilot;
    const Base *home = &g->base[side(g, 0)];
    float y = g->until > g->t ? 466 : 588;
    LcXZ center = {1150, y + 10};
    float zoom = 89 / g->radius;
    lc_panel(c, 1047, y - 111, 206, 225, 8, 0x416479, 195);
    lc_panel(c, 1048, y - 110, 204, 223, 7, 0x081421, 246);
    lc_text(c, 1087, y - 103, 149, 11, ICE, "S E C T O R   R A D A R");
    pip(c, center, 93, 0x305570);
    pip(c, center, 91, 0x07101d);
    pip(c, center, 3, MINT);
    for (int k = 1; k <= 2; k++) {
        pip(c, advance(center, docks[k], zoom), 2, k == 1 ? GOLD : VIOLET);
    }
    for (int j = 0; j < g->rocks; j++) {
        Rock b = g->rock[j];
        if (b.slot < 0 && !b.hp) {
            continue;
        }
        pip(c, advance(center, (LcXZ){b.p.x, -b.p.z}, zoom), b.hp ? 3 : 1.8f, GOLD);
    }
    for (int j = 0; j < g->drops; j++) {
        Drop d = g->drop[j];
        pip(c, advance(center, (LcXZ){d.p.x, -d.p.z}, zoom), 2.1f, hue[d.kind]);
    }
    for (int i = 0; i < g->n; i++) {
        const Pilot *p = g->pilot + i;
        if (p->bombEnd > g->t) {
            LcXZ b = advance(center, (LcXZ){p->bomb.x, -p->bomb.z}, zoom);
            float size = zoom * gravity;
            lc_panel(c, b.x - size, b.z - size, size * 2, size * 2, size, VIOLET, 106);
        }
        if (p->hp) {
            LcXZ d = advance(center, (LcXZ){p->p.x, -p->p.z}, zoom);
            if (!i) {
                pip(c, d, 5, 0xffffff);
            }
            pip(c, d, 3.5f, r->color[i]);
        }
    }
    for (int i = 0; i < g->sides; i++) {
        const Base *p = g->base + i;
        LcXZ d = advance(center, (LcXZ){p->at.x, -p->at.z}, zoom);
        unsigned color = p->hp ? r->color[p->owner] : 0x5a6d7b;
        if (p == home && p->alarm > g->t) {
            pip(c, d, 12 + 4 * sinf(g->t * .18f), 0xd13338);
        }
        for (int k = -1; k <= 1; k += 2) {
            lc_line(c, d.x - 2.6f, d.z - k * 2.6f, d.x + 2.6f, d.z + k * 2.6f, 7, color, 255);
        }
        lc_panel(c, d.x - 2, d.z - 2, 4, 4, 0, 0x06121c, 255);
    }
    if (g->teamMode) {
        lc_text(c, 833, y - 4, 198, 46, 0xffb515, "T%d · $%d", side(g, 0) + 1, home->cash);
        lc_text(c, 833, y + 50, 203, 13, 0xffffff, "TEAM BASE · %d/%d HP", home->hp, home->maximum);
    } else {
        lc_text(c, 933, y + 18, 106, 42, GOLD, "$%d", home->cash);
    }
    if (me->lasers) {
        lc_text(c, 930, y + 72, 105, 13, GOLD, "LASER   x%d", me->lasers);
    }
    if (me->charges) {
        lc_text(c, 930, y + 90, 105, 13, VIOLET, "BOMB   x1");
    }
    if (home->hp) {
        LcXZ a = {g->teamMode ? 784 : 881, y + 65}, n = lc_direction(lc_sub(home->at, me->p));
        n.z = -n.z;
        if (squared(n) < .01f) {
            n = (LcXZ){0, -1};
        }
        LcXZ tip = advance(a, n, 19), tail = advance(a, n, -16);
        unsigned color = me->warpAt <= g->t ? ICE : 0x546476;
        lc_line(c, tip.x, tip.z, tail.x, tail.z, 5, color, 255);
        for (int k = -1; k <= 1; k += 2) {
            LcXZ b = advance(tip, lc_rotate(n, -k * .7f), -20);
            lc_line(c, tip.x, tip.z, b.x, b.z, 5, color, 255);
        }
        if (g->t < me->warpAt) {
            lc_text(c, a.x - 5, y + 86, 36, 15, ICE, "%d", (me->warpAt - g->t + 59) / 60);
        }
    }
}
static void status(View v, const Sector *g, const LcRound *r, LcCanvas *c) {
    const Pilot *me = g->pilot;
    const Base *home = &g->base[side(g, 0)];
    if (home->alarm > g->t) {
        for (int j = 0; j < 6; j++) {
            int alpha = (6 - j) * (10 + 6 * sinf(g->t * .18f));
            int b = j * 6;
            lc_panel(c, b, 0, 6, 720, 0, 0xff2634, alpha);
            lc_panel(c, 1274 - b, 0, 6, 720, 0, 0xff2634, alpha);
            lc_panel(c, 0, b, 1280, 6, 0, 0xff2634, alpha);
            lc_panel(c, 0, 714 - b, 1280, 6, 0, 0xff2634, alpha);
        }
    }
    int left = (END - g->t + 59) / 60;
    if (!r->practice) {
        if (g->teamMode) {
            lc_panel(c, 991, 19, 122, 88, 0, 0x37719b, 255);
            lc_panel(c, 992, 20, 120, 86, 0, 0x020610, 255);
            lc_center(c, 992, 30, 120, 30, 0xffffff, "%02d:%02d", left / 60, left % 60);
            lc_center(c, 992, 78, 120, 9, ICE, "ROUND REMAINING");
        } else {
            lc_text(c, 608, 15, 112, 24, g->surge ? VIOLET : ICE, "%d:%02d", left / 60, left % 60);
        }
    }
    if (g->warnings) {
        lc_text(c, 550, 51, 215, 17, GOLD, "GOLD RUSH IN %d", (g->arrive - g->t + 59) / 60);
    } else if (g->surge) {
        lc_text(c, 572, 51, 150, 17, VIOLET, "VOID SURGE");
    }
    if (me->rebirth) {
        lc_text(c, 545, 280, 214, 22, ICE, "RESPAWN IN %d", (me->rebirth - g->t + 59) / 60);
    } else if (g->watch) {
        lc_name(c, 547, 82, 210, 18, r->color[g->watch], g->watch);
    } else if (g->t < g->notice) {
        lc_text(c, 562, 87, 238, 17, g->reason < 5 ? hue[g->reason] : GOLD, "%s",
                g->reason < 5 ? powers[g->reason] : "PURCHASE UNAVAILABLE");
    } else if (me->boostEnd > g->t) {
        lc_text(c, 540, 87, 234, 17, GOLD, "LAST STAND  +  BOOST");
    }
    float x = 435;
    for (int k = 0; k < 5; k++) {
        int end = k == 4                    ? me->shieldEnd
                  : k == 3                  ? me->rapidEnd
                  : (me->weapon & (1 << k)) ? me->weaponEnd
                                            : 0;
        if (end <= g->t) {
            continue;
        }
        lc_text(c, x, 115, 90, 12, hue[k], "%s %d", powers[k], (end - g->t + 59) / 60);
        lc_panel(c, x, 134, 88 * (end - g->t) / 720.f, 3, 0, hue[k], 240);
        x += 96;
    }
    for (int j = 0; j < 3; j++) {
        if (visible(v, docks[j], 2)) {
            LcXZ q = screen(v, docks[j]);
            unsigned col = j == 0 ? MINT : j == 1 ? GOLD : VIOLET;
            if (me->hp && j == station(me->p)) {
                lc_panel(c, q.x - 148, q.z - 119, 296, 68, 7, 0x081522, 239);
                lc_text(c, q.x - 129, q.z - 112, 258, 18, col, "%s   $%d",
                        !j       ? (home->hp ? "BASE +10 HP" : "REBUILD BASE")
                        : j == 1 ? "HEAVY LASER x3"
                                 : "GRAVITY BOMB",
                        prices[j]);
                lc_text(c, q.x - 41, q.z - 82, 99, 17, 0xf1faff, "[E] BUY");
            } else {
                lc_text(c, q.x - 12, q.z + 32, 50, 14, col, "$%d", prices[j]);
            }
        }
    }
    radar(g, r, c);
    radio_panel(g, r, c);
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Sector *g = data;
    lc_camera(s, 0, 6, 0, 0, -LC_PI * .5f, .8f);
    s->boardView = s->blackStage = s->minimalHud = true;
    lc_heading(s, g->teamMode ? "VoidWars Teams" : "VoidWars");
    View v = {&s->plot, g->camera, 360 / halfView};
    float shake = fmaxf((g->shake - g->t) * .3f / 27, (g->pilot->hurt - g->t) * .14f / 12);
    if (shake > 0) {
        v.eye = advance(v.eye, unit(g->t * 2.37f), shake);
    }
    starfield(v);
    // The plot covers 64 by 36 metres. Drift the nebulae slower than the star layer.
    float dx = -.08f * v.eye.x, dz = -.05f * v.eye.z;
    lc_halo(s, (LcVec){dx - 16, .4f, dz - 10}, (LcVec){32, 2.2f, 14}, 0x3855be, .067f);
    lc_halo(s, (LcVec){dx + 19, .4f, dz + 8}, (LcVec){30, 2, 15}, g->teamMode ? 0xaf334e : 0x772887, .058f);
    ring(v, (LcXZ){0}, g->radius, 184, .075f, 0x4998cc, 170);
    stations(v, g);
    for (int i = 0; i < g->sides; i++) {
        base(v, g->base + i, g->t, r->color[g->base[i].owner]);
    }
    for (int i = 0; i < g->n; i++) {
        ship(v, g->pilot + i, g->t, r->color[i]);
    }
    for (int k = 0; k < g->bolts; k++) {
        Bolt b = g->bolt[k];
        unsigned color = r->color[b.owner];
        if (b.explosive) {
            ring(v, b.p, .27f, 8, .15f, color, 255);
        } else {
            neon(v, advance(b.p, lc_direction(b.v), -.86f), b.p, .11f, color, 255, 120);
        }
    }
    debris(v, g);
    for (int i = 0; i < g->n; i++) {
        const Pilot *p = g->pilot + i;
        if (!p->hp || !visible(v, p->p, 1)) {
            continue;
        }
        LcXZ q = screen(v, p->p);
        const Base *b = &g->base[side(g, i)];
        LcXZ nozzle = screen(v, local(p, 0, -.64f));
        LcVec at = {nozzle.x / 20 - 32, .35f, nozzle.z / 20 - 18};
        if (squared(p->v) > 1) {
            lc_halo(s, at, (LcVec){1.16f, .72f, 1.16f}, r->color[i], .32f);
            lc_emit(s, at, r->color[i], g->t * 31u + i,
                    (LcParticles){.count = 2,
                                  .radius = .075f,
                                  .endRadius = .004f,
                                  .life = .23f,
                                  .opacity = .76f,
                                  .velocity = {(nozzle.x - q.x) * .27f, 0, (nozzle.z - q.z) * .27f},
                                  .spread = .79f});
        }
        float dy = b->hp && lc_dist(b->at, p->p) < 3.1f ? fmaxf(29, screen(v, b->at).z - q.z + 51) : 29;
        if (g->teamMode) {
            for (int j = 0; j < i; j++) {
                if (g->pilot[j].hp && lc_dist(p->p, g->pilot[j].p) < 1.6f) {
                    dy += 17;
                }
            }
            lc_text(&s->canvas, q.x - 60, q.z + dy, 36, 13.5f, r->color[i], "T%d ·", side(g, i) + 1);
        }
        lc_name(&s->canvas, q.x - 23, q.z + dy, 94, 13.5f, r->color[i], i);
    }
    if (r->pointer.inside && !on_hud(g, r->pointer)) {
        LcXZ q = pointer(g, r->pointer);
        ring(v, q, .28f, 12, .055f, ICE, 212);
        for (int j = 0; j < 4; j++) {
            LcXZ d = unit(j * LC_PI * .5f);
            neon(v, advance(q, d, .32f), advance(q, d, .56f), .055f, ICE, 245, 0);
        }
    }
    lc_neon_plot(s, .52f);
    status(v, g, r, &s->canvas);
}
