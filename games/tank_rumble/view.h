#pragma once
static const unsigned ink = 0x17161c, paper = 0xfffcf1, gold = 0xffb657;
static const char *const names[] = {"LIGHT   ·   Jeep", "MEDIUM   ·   Striker", "HEAVY   ·   Rhino"};
static const char *const cards[] = {"light", "medium", "heavy"};
static const char *const powers[] = {"", "health", "turbo", "mines", "missiles", "shield"};
static void panel(LcCanvas *c, float x, float y, float w, float h) {
    lc_panel(c, x, y, w, h, 9, gold, 202);
    lc_panel(c, x + 1, y + 1, w - 2, h - 2, 8, ink, 231);
}
static void select_tank(const Match *g, LcScene *s) {
    const char *const details[] = {"Fast · 3 HP · machine gun", "Balanced · 5 HP · cannon",
                                   "Slow · 8 HP · explosive cannon"};
    LcCanvas *c = &s->canvas;
    lc_free_cursor(s);
    panel(c, 249, 129, 782, 307);
    lc_center(c, 249, 144, 782, 26, paper, "CHOOSE YOUR TANK");
    for (int i = 0; i < 3; i++) {
        float x = card(i);
        bool over = g->hover == i;
        if (over || (g->p->chosen && g->p->next == i)) {
            lc_panel(c, x - 3, 186, 238, 198, 5, gold, 255);
        }
        lc_panel(c, x, 189, 232, 192, 3, 0x101114, 255);
        lc_image(c, cards[i], x, 189, 232, 130, over ? 255 : 233);
        lc_center(c, x + 2, 325, 228, 17, paper, "%s", names[i]);
        lc_center(c, x + 3, 354, 226, 13, 0xdddcd6, "%s", details[i]);
        lc_panel(c, x + 6, 195, 23, 24, 4, ink, 224);
        lc_center(c, x + 6, 199, 23, 14, paper, "%d", i + 1);
    }
    int time = g->playing ? g->p->respawn - g->tick : 480 - g->select;
    lc_center(c, 271, 399, 738, 16, gold,
              g->playing ? "Respawning in %.1f s" : "Deploying in %.1f s    ·    Default is Striker",
              time * dt);
}
static void hud(const Match *g, LcScene *s) {
    if (!g->playing) {
        select_tank(g, s);
        return;
    }
    const Tank *p = g->p;
    LcCanvas *c = &s->canvas;
    int lead = 0;
    for (int i = 1; i < g->n; i++) {
        if (g->p[i].score > g->p[lead].score) {
            lead = i;
        }
    }
    panel(c, 513, 16, 254, 89);
    lc_text(c, 554, 28, 64, 32, paper, "%d", p->score);
    lc_text(c, 604, 45, 151, 14, paper, "/ 10 ELIMINATIONS");
    lc_text(c, 536, 79, 62, 14, paper, "Leader");
    lc_name(c, 600, 79, 115, 14, paper, lead);
    lc_text(c, 723, 79, 39, 14, paper, "%d", g->p[lead].score);
    if (!g->practice) {
        int left = (DURATION - g->tick + 59) / 60;
        panel(c, 779, 22, 90, 40);
        lc_center(c, 779, 30, 90, 20, left <= 10 ? 0xff755a : paper, "%d:%02d", left / 60, left % 60);
    }
    panel(c, 16, 16, 112, 119);
    if (p->held) {
        lc_image(c, powers[p->held], 42, 25, 60, 60, 255);
        lc_center(c, 16, 90, 112, 15, paper, "%s",
                  p->held == SHIELD    ? "SHIELD"
                  : p->held == MINE    ? "MINES"
                  : p->held == MISSILE ? "MISSILES"
                                       : "TURBO");
        lc_center(c, 16, 110, 112, 14, gold, "x%d", p->charges);
    } else {
        lc_center(c, 16, 101, 112, 13, paper, "NO POWER-UP");
    }
    if (!p->hp) {
        select_tank(g, s);
        return;
    }
    lc_reticle(s, .5f, .5f);
    int max = spec[p->kind].hp / 10;
    panel(c, 562, 651, 156, 52);
    lc_center(c, 562, 660, 156, 13, paper, "HP  %g / %d", p->hp * .1, max);
    for (int i = 0; i < max; i++) {
        float step = 136.f / max;
        lc_panel(c, 574 + i * step, 682, step - 4, 11, 1, 0x343239, 255);
        lc_panel(c, 574 + i * step, 682, (step - 4) * lc_clamp(p->hp * .1f - i, 0, 1), 11, 1,
                 p->hp <= 10 ? 0xf35237 : 0x73da60, 255);
    }
    for (int i = 0; i < 3; i++) {
        lc_panel(c, 556 + 56 * i, 640, 52 * lc_clamp(.1f * p->shield - i, 0, 1), 7, 1, 0x66beff, 255);
    }
}
static void forest(const Match *g, LcScene *s) {
    s->minimalHud = true;
    lc_heading(s, "Tank Rumble");
    lc_sunlight(s, (LcVec){.53f, -1, .36f}, (LcVec){1.04f, 1.01f, 1.04f}, (LcVec){.61f, .68f, .72f});
    lc_fog(s, (LcVec){.40f, .58f, .72f}, 9, 142, .81f);
    lc_prop(s, "dirt", 0, 0, 0, 0, 1, 0xffffff);
    for (int j = 0; j < 9; j++) {
        char name[24];
        snprintf(name, sizeof name, "woods%d", j);
        lc_prop(s, name, 0, 0, 0, 0, 1, 0xdde1ff);
    }
    for (int i = 0; i < WALLS; i++) {
        const Block *b = cover + SOLID + i;
        lc_prop(s, g->wall[i] ? "logs" : "rubble", b->center.x, 0, b->center.z, lc_bearing(b->axis), 1,
                0xffffff);
    }
    const unsigned colors[] = {0x484c41, 0x6ef687, 0xfade44, 0xff7137, 0xff4461, 0x68a5fa};
    for (int i = 0; i < 8; i++) {
        int type = g->pad[i].kind;
        V at = pads[i];
        float radius = 2.4f;
        lc_prop(s, "disk", at.x, .085f - radius * .5f, at.z, 0, radius, colors[type]);
        if (type) {
            char name[24];
            snprintf(name, sizeof name, "icon%d", type);
            lc_prop(s, name, at.x, 1.5f + .18f * sinf(g->tick * .047f + i), at.z, -s->yaw, 1.12f, 0xffffff);
        }
    }
}
static void vehicle(const Match *g, LcScene *s, const LcRound *r, int i) {
    const Tank *p = g->p + i;
    if (!p->hp) {
        return;
    }
    V x = p->pos;
    float load = lc_clamp(fabsf(p->rate) / spec[p->kind].forward, 0, 1);
    float y = (.004f + .014f * load) * sinf(47 * (dt * g->tick + i));
    char name[24];
    snprintf(name, sizeof name, "body%d", p->kind);
    if (lc_prop(s, name, x.x, y, x.z, p->heading, 1, 0xffffff)) {
        lc_prop_angles(s, p->tilt, p->roll + (.08f + .25f * load) * rad * sinf(31 * (dt * g->tick + i)),
                       false);
    }
    if (p->kind == JEEP) {
        for (int j = 0; j < 4; j++) {
            V pos = lc_add(x, lc_rotate(lc_xz(wheel[j]), p->heading));
            snprintf(name, sizeof name, "tire%d", j);
            if (lc_prop(s, name, pos.x, wheel[j].y, pos.z, p->heading + (j < 2 ? p->steer : 0), 1,
                        0xffffff)) {
                lc_prop_angles(s, p->spin, 0, false);
            }
        }
    }
    V mount = lc_add(x, lc_rotate(lc_xz(pivot[p->kind]), p->heading));
    if (p->flash > g->tick) {
        mount = offset(mount, p->gun, -.04f * (p->flash - g->tick));
    }
    snprintf(name, sizeof name, "gun%d", p->kind);
    if (lc_prop(s, name, mount.x, pivot[p->kind].y + y, mount.z, p->gun, 1, 0xffffff)) {
        lc_prop_angles(s, p->tilt, p->roll, false);
    }
    float radius = spec[p->kind].radius + .23f;
    lc_prop(s, "disk", x.x, .049f - radius * .5f, x.z, 0, radius, r->color[i]);
    if (p->protect > g->tick || p->shield) {
        float a = p->shield ? .33f : .09f + .04f * sinf(g->tick * .18f);
        lc_band(s, lc_xyz(x, a), radius + .23f, .13f, .1f, p->shield ? 0x6acaff : 0xffef85, 28, 0, 0);
    }
    if (p->flash > g->tick) {
        V at = offset(x, p->gun, spec[p->kind].muzzle);
        lc_box(s, at.x, spec[p->kind].barrel, at.z, .27f, .29f, .27f, 0xffbb42);
    }
    if (load > .4f && !(g->tick % 9)) {
        V back = offset(x, p->heading, -radius);
        lc_burst(s, p->turbo > g->tick ? LC_FIRE : LC_DUST, back.x, .21f, back.z, 0xc48d52, g->tick + i);
    }
}
static void effects(const Match *g, LcScene *s) {
    for (int i = 0; i < WRECKS; i++) {
        const Wreck *w = g->wreck + i;
        int age = g->tick - w->birth;
        if (!w->birth || age > 240) {
            continue;
        }
        char name[24];
        snprintf(name, sizeof name, "wreck%d", w->kind);
        lc_prop(s, name, w->pos.x, -3 * lc_smooth((age - 183) / 57.f), w->pos.z, w->heading, 1, 0xffffff);
        if (age < 180 && !(age % 8)) {
            lc_burst(s, LC_SMOKE, w->pos.x, 1.35f, w->pos.z, 0x484342, w->birth + age / 8);
        }
    }
    LcPropGroup mines = {0};
    for (int i = 0; i < g->mines; i++) {
        const Mine *m = g->mine + i;
        lc_repeat(s, &mines, "mine", lc_xyz(m->pos, .03f), 0, 0, 1, 0xffffff);
        if (m->armed <= g->tick && g->tick % 36 < 12) {
            lc_box(s, m->pos.x, .27f, m->pos.z, .18f, .12f, .18f, 0xff362c);
        }
    }
    for (int i = 0; i < g->shots; i++) {
        const Shot *b = g->shot + i;
        float t = lc_clamp((g->tick - b->expires + 45) / 45.f, 0, 1);
        float y = spec[b->gun].barrel * (1 - t) + 1.3f * t;
        float size = b->missile ? .22f : b->gun == JEEP ? .051f : .16f;
        V tail = lc_sub(b->pos, lc_mul(b->delta, b->missile ? 2 : 1.5f));
        lc_segment(s, lc_xyz(tail, y), lc_xyz(b->pos, y), size, b->missile ? 0xf0482b : 0xffc159);
        if (b->missile && !(g->tick % 4)) {
            lc_burst(s, LC_SMOKE, tail.x, y, tail.z, 0xe0ddce, g->tick + i);
        }
    }
    for (int i = 0; i < 64; i++) {
        const Impact *m = g->impact + i;
        if (m->time && m->time == g->tick) {
            lc_burst(s, m->kind, m->pos.x, m->y, m->pos.z, m->color, m->time + i);
        }
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Match *g = data;
    LcVec eye = camera(g);
    if (g->p->pain > g->tick) {
        float k = (g->p->pain - g->tick) / 9.f;
        eye.x += sinf(g->tick * 2) * k * k * .19f;
        eye.y += cosf(g->tick * 1.6f) * k * k * .16f;
    }
    lc_camera(s, eye.x, eye.y, eye.z, LC_PI - g->yaw, -g->pitch, LC_PI / 3);
    forest(g, s);
    for (int i = 0; i < g->n; i++) {
        vehicle(g, s, r, i);
    }
    effects(g, s);
    hud(g, s);
}
