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
    panel(c, 466, 16, 348, 64);
    lc_center(c, 478, 31, 62, 26, gold, "%d", p->score);
    lc_text(c, 540, 28, 110, 13, paper, "OF 10 KILLS");
    lc_name(c, 540, 49, 108, 14, 0xd7dbda, lead);
    lc_text(c, 644, 49, 45, 14, gold, "%d", g->p[lead].score);
    lc_panel(c, 692, 27, 1, 42, 0, 0xb4a391, 122);
    if (!g->practice) {
        int left = (DURATION - g->tick + 59) / 60;
        lc_center(c, 699, 33, 108, 23, left <= 10 ? 0xff755a : paper, "%d:%02d", left / 60, left % 60);
    } else {
        lc_center(c, 699, 38, 108, 14, gold, "PRACTICE");
    }
    if (p->held) {
        panel(c, 24, 624, 182, 77);
        lc_marker(c, "ring", 62, 662, 64, 64, gold, 220);
        lc_image(c, powers[p->held], 40, 640, 44, 44, 255);
        lc_text(c, 105, 642, 92, 15, paper, "%s",
                p->held == SHIELD    ? "SHIELD"
                : p->held == MINE    ? "MINES"
                : p->held == MISSILE ? "MISSILES"
                                     : "TURBO");
        lc_text(c, 105, 667, 93, 14, gold, "x%d", p->charges);
    }
    if (!p->hp) {
        select_tank(g, s);
        return;
    }
    lc_marker(c, "ring", 640, 360, 37, 37, ink, 190);
    lc_marker(c, "ring", 640, 360, 32, 32, paper, 240);
    lc_panel(c, 638, 358, 4, 4, 2, paper, 255);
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
    if (lc_prop(s, "dirt", 0, 0, 0, 0, 1, 0xffffff)) {
        lc_ground_marks(s, g->tick, &g->tracks);
    }
    lc_volume(s, (LcVolume){LC_MIST, {0, 4, 0}, {70, 9, 70}, 0xd4dcca, .004f, .0035f});
    lc_sunbeam(s, (LcVec){-14, 15, 5}, 15, 5, .063f);
    lc_sunbeam(s, (LcVec){11, 13, -17}, 13, 3, .09f);
    s->scenery = true;
    lc_prop(s, "woods", 0, 0, 0, 0, 1, 0xdde1ff);
    lc_bloom(s, .19f, 1.44f);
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
    if (fabsf(p->speed) > 3 && !((g->tick + i) % 4) && lc_dist(x, g->p->pos) < 34) {
        V rear = offset(x, p->heading, -copysignf(spec[p->kind].radius, p->speed));
        lc_emit(s, lc_xyz(rear, .26f), 0xe0b77f, g->tick * N + i,
                (LcParticles){.velocity = {0, .82f, 0},
                              .count = 4,
                              .radius = .19f,
                              .endRadius = .51f,
                              .life = .5f,
                              .spread = .85f,
                              .opacity = .18f});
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
        LcVec muzzle = lc_xyz(at, spec[p->kind].barrel);
        lc_point_light(
            s, (LcPointLight){.at = muzzle, .color = {1, .44f, .08f}, .intensity = 15, .radius = 4});
        lc_emit(s, muzzle, 0xffd66d, g->tick * 13 + i,
                (LcParticles){.velocity = lc_xyz(lc_mul(lc_forward(p->gun), 5), .4f),
                              .life = .09f,
                              .radius = .18f,
                              .endRadius = .025f,
                              .spread = 2,
                              .opacity = .86f,
                              .count = 6});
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
        if (age < 150) {
            float heat = lc_clamp((150 - age) / 45.f, 0, 1);
            LcVec at = lc_xyz(w->pos, 1.05f);
            LcVec smoke = lc_vadd(at, (LcVec){.5f, 1.9f, 0});
            lc_volume(s, (LcVolume){LC_PLUME, smoke, {1.65f, 3, 1.65f}, 0x483e38, heat * 1.1f, .018f});
            lc_halo(s, at, (LcVec){1.8f, 1.25f, 1.8f}, 0xff6a10, .4f * heat);
            lc_point_light(s, (LcPointLight){.at = at,
                                             .color = {1, .22f, .025f},
                                             .intensity = heat * (19 + 5 * sinf(age * 1.76f)),
                                             .radius = 6});
            if (!(age % 3)) {
                lc_emit(s, at, 0xff5816, g->tick * 13 + i,
                        (LcParticles){.velocity = {.24f, 2, 0},
                                      .life = .68f,
                                      .radius = .69f * heat,
                                      .endRadius = .04f,
                                      .spread = 1.1f,
                                      .opacity = .68f,
                                      .count = 5});
                lc_emit(s, at, 0xffce43, g->tick * 27 + i,
                        (LcParticles){.velocity = {0, 3, 0},
                                      .life = .32f,
                                      .radius = .45f * heat,
                                      .endRadius = .09f,
                                      .spread = 1.3f,
                                      .opacity = .87f,
                                      .count = 4});
            }
        }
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
        lc_emission(s, b->missile ? 6 : 3);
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
