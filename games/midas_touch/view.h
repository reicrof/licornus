#pragma once
static const unsigned north = 0x4dd4eb, south = 0xf57a7a, cream = 0xfaeaba, ink = 0x091710;
static unsigned team_color(int t) { return t ? south : north; }
static void marker(LcScene *s, V pos, float radius, float y, unsigned tint) {
    lc_prop(s, "marker", pos.x, y - radius * .5f, pos.z, 0, radius, tint);
}
static void avatar(LcScene *s, const Garden *g, int i) {
    const Player *p = g->p + i;
    const char *clip = p->king        ? (p->touch >= 0               ? "gild"
                                         : lc_length(p->input) > .1f ? "run"
                                                                     : "idle")
                       : p->load >= 0 ? "lift"
                                      : "hover";
    V v = p->visual;
    lc_actor(s, i, v.x, p->height, v.z, p->yaw, clip, p->phase);
    marker(s, v, i ? .55f : .8f, .092f, team_color(p->team));
    if (p->king) {
        lc_attach(s, i, "Head", "crown", (LcVec){0, .25f, 0}, 0, 1, 0xffffff);
    } else if (lc_prop(s, "wings", v.x, 1.13f + p->height, v.z, p->yaw, 1, 0xffffff)) {
        lc_prop_angles(s, 0, sinf(p->phase * 32 + i) * 12 * deg, false);
    }
}
static void meter(LcScene *s, const Prize *o, float offset) {
    V pos = lc_add(o->visual, lc_mul((V){cosf(s->yaw), sinf(s->yaw)}, offset));
    float x, bottom, y, top;
    if (!lc_project(s, lc_xyz(pos, .25f + o->lift), &x, &bottom) ||
        !lc_project(s, lc_xyz(pos, 1.95f + o->lift), &y, &top)) {
        return;
    }
    LcCanvas *c = &s->canvas;
    float w = fmaxf(5, (bottom - top) * .17f), fill = (bottom - top) * o->ticks / duration(o);
    lc_panel(c, x - w * .5f, top - 2, w, bottom - top + 4, 0, 0xb9a976, 255);
    lc_panel(c, x - w * .38f, top - 1, w * .76f, bottom - top + 2, 0, 0x0b0e0a, 255);
    lc_panel(c, x - w * .3f, bottom - fill, w * .6f, fill, 0, o->active ? 0xe8d6a0 : 0x9e9675, 255);
}
static void treasure(LcScene *s, const Garden *g, int k, bool select) {
    const Prize *o = g->item + k;
    if (o->delivered) {
        return;
    }
    const char *base[] = {"mushroom", "acorn", "pebble", "urn", "pear", "relic"};
    const char *coat[] = {"m_gold", "a_gold", "p_gold", "u_gold", "f_gold", "r_gold"};
    int type = o->tier == 3 ? 5 : k % 5;
    V v = o->visual;
    float size = .7f + .3f * o->tier;
    if (!gold(o)) {
        lc_prop(s, base[type], v.x, o->lift, v.z, 0, size, 0xffffff);
    }
    if (o->ticks && lc_prop(s, coat[type], v.x, o->lift, v.z, 0, size, 0xffffff)) {
        s->propWeights[s->props - 1][0] = (float)o->ticks / duration(o);
    }
    if (select) {
        marker(s, v, .9f + .3f * o->tier, .085f + o->lift, 0xf7f2d6);
    }
    if (lc_dist(g->p->pos, o->pos) > 24) {
        return;
    }
    if (!gold(o) && o->ticks) {
        LcVec seam = lc_xyz(v, o->lift + size * (float)o->ticks / duration(o));
        lc_beacon(s, seam, 0xffb433, size * .94f, .93f);
        lc_motes(s, seam, (LcVec){size * .41f, .12f, size * .41f}, g->tick + k, 0xffdf5d, .036f, .66f);
        meter(s, o, .45f + size * ((float[]){.725f, .56f, .68f, .55f, .575f, 1.03f})[type]);
    }
    float x, y;
    if (!lc_project(s, lc_xyz(v, o->lift), &x, &y) || y < 58 || y > 644) {
        return;
    }
    char hands[48], speed[40] = "";
    if (o->count[0] && o->count[1]) {
        snprintf(hands, sizeof hands, "N %d : %d S · need %d", o->count[0], o->count[1], required(g, o));
    } else {
        snprintf(hands, sizeof hands, "%d/%d", o->n, required(g, o));
    }
    if (o->n) {
        float percent = rate(g, o) * 100;
        if (!percent) {
            strcpy(speed, " · LOCKED");
        } else {
            snprintf(speed, sizeof speed,
                     fabsf(percent - roundf(percent)) < .01f ? " · %.0f%%" : " · %.1f%%", percent);
        }
    }
    unsigned tint = o->owner < 0 ? cream : team_color(o->owner);
    float w = (o->n ? 230 : 112) + (o->tier == 3 ? 106 : 0);
    char text[112];
    snprintf(text, sizeof text, "%s%s · %dpt%s", o->tier == 3 ? "CENTER RELIC · " : "", hands, value(o),
             speed);
    lc_center(&s->canvas, x - w * .5f + 1, y + 5, w, 14, ink, "%s", text);
    lc_center(&s->canvas, x - w * .5f, y + 4, w, 14, tint, "%s", text);
}
static void plates(LcScene *s, const Garden *g) {
    LcCanvas *c = &s->canvas;
    LcLabels placed = {0};
    for (int i = 0; i < g->n; i++) {
        const Player *p = g->p + i;
        float x, y;
        if (lc_dist(p->pos, g->p->pos) > 28 ||
            !lc_project(s, lc_xyz(p->visual, p->height + 2.3f), &x, &y) || y < 65 || y > 660) {
            continue;
        }
        float w = 92 + (p->king ? 28 : 0) + (!i ? 44 : 0);
        float l = lc_clamp(x - w * .5f, 6, 1274 - w), t = y - 10;
        unsigned color = team_color(p->team);
        for (int j = 0; j < 23; j++) {
            t = y - 10 + ((j + 1) / 2) * (j % 2 ? -23 : 23);
            if (t < 61 || t > 638 || !lc_reserve_label(&placed, l, t, w, 20)) {
                continue;
            }
            if (j) {
                lc_line(c, x, y, l + w * .5f, t + 10, 1, color, 159);
            }
            lc_panel(c, l, t, w, 20, 1, ink, 227);
            if (!i) {
                lc_text(c, l + 6, t + 2, 41, 13, color, "YOU ·");
            }
            lc_center_name(c, l + 5 + (!i ? 44 : 0), t + 2, 82, 14, color, i);
            if (p->king) {
                lc_text(c, l + w - 26, t + 2, 24, 14, color, "[M]");
            }
            break;
        }
    }
}
static void hud(const Garden *g, LcScene *s, const LcRound *r) {
    LcCanvas *c = &s->canvas;
    const Player *p = g->p;
    const char *team = p->team ? "SOUTH" : "NORTH";
    int left = (LIMIT - g->tick + 59) / 60;
    lc_panel(c, 330, 11, 620, 36, 1, 0x0a1a17, 247);
    lc_center(c, 330, 15, 210, 22, north, "NORTH  %d", g->score[0]);
    lc_center(c, 550, 15, 180, 22, 0xfffefb, "%d:%02d", left / 60, left % 60);
    lc_center(c, 740, 15, 210, 22, south, "SOUTH  %d", g->score[1]);
    const char *hint = p->king        ? "MIDAS   ·   Hold E nearby to turn objects gold"
                       : p->load >= 0 ? "WORKER   ·   Steer together   ·   E to drop"
                                      : "WORKER   ·   E to attach to the nearest object";
    lc_panel(c, 298, 666, 684, 34, 1, ink, 222);
    lc_center(c, 300, 673, 680, 17, 0xfffefb, "%s   ·   %s   ·   Base %.0fm", team, hint,
              lc_dist(p->pos, base(p->team)));
    if (!r->practice && g->tick < 42) {
        unsigned first = c->count, accent = team_color(p->team);
        lc_panel(c, 245, 256, 790, 208, 1, accent, 255);
        lc_panel(c, 247, 258, 786, 204, 0, 0x090f0e, 250);
        lc_center(c, 261, 269, 758, 16, accent, "YOUR TEAM · %s", team);
        lc_center(c, 261, 298, 758, 46, 0xfff5d6, "You are %s !", p->king ? "Midas" : "a worker");
        if (p->king) {
            lc_center(c, 265, 373, 750, 22, 0xfffefb, "Hold E near an object to fill its gold meter.");
            lc_center(c, 265, 402, 750, 22, 0xfffefb, "Your workers carry it to the %s base to score.",
                      team);
        } else {
            lc_center(c, 265, 373, 750, 22, 0xfffefb, "Press E to grab objects. Bring gold to the %s base.",
                      team);
            lc_center(c, 265, 402, 750, 22, 0xfffefb, "Team up for heavy loads and outnumber opponents!");
        }
        lc_canvas_fade(c, first, 1 - g->tick / 42.f);
    }
}
static void draw(const void *state, const LcRound *r, LcScene *s) {
    const Garden *g = state;
    if (!g->n) {
        return;
    }
    s->minimalHud = true;
    lc_orbit(s, g->focus, g->yaw, -g->pitch, g->zoom, 58 * deg);
    lc_bloom(s, .12f, 1.25f);
    lc_sunlight(s, (LcVec){-.38f, -.74f, -.55f}, (LcVec){1.45f, 1.42f, 1.36f}, (LcVec){.68f, .73f, .72f});
    lc_fog(s, (LcVec){.6f, .8f, 1}, 0, 220, 0);
    lc_sky(s, "sky", 135, 0xf0fcff);
    lc_volume(s, (LcVolume){LC_MIST, {0, .3f, 0}, {50, 4, 50}, 0xffd69c, .007f, .0028f});
    lc_motes(s, g->focus, (LcVec){9, 2.4f, 9}, r->tick, 0xffdc4c, .038f, .35f);
    lc_prop(s, "garden", 0, 0, 0, 0, 1, 0xffffff);
    int target = g->p->load >= 0 ? g->p->load : g->p->touch >= 0 ? g->p->touch : nearest(g, g->p);
    for (int k = 0; k < COUNT; k++) {
        treasure(s, g, k, k == target);
    }
    for (int i = 0; i < g->n; i++) {
        avatar(s, g, i);
    }
    plates(s, g);
    hud(g, s, r);
}
