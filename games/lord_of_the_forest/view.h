#pragma once
static void landscape(const Forest *g, LcScene *s) {
    float h = g->half;
    if (lc_prop(s, "turf", 0, -.3f, 0, 0, 2 * h + 12, 0x64833f)) {
        s->propHeight[s->props - 1] = .6f;
    }
    for (int side = 0; side < 4; side++) {
        float angle = side * LC_PI / 2;
        LcXZ p = lc_mul(lc_forward(angle), h + .3f);
        if (lc_prop(s, "rim", p.x, .2f, p.z, angle, 2 * h + 1.2f, 0x475530)) {
            s->propHeight[s->props - 1] = .4f;
        }
    }
    static const char *const models[] = {"tree1", "tree2", "tree1", "tree2",
                                         "rock5", "rock1", "rock2", "rock3"};
    const Bird *eye = g->bird + g->watch;
    LcXZ from = {s->eye.x, s->eye.z};
    for (int i = 0; i < COVER + 20; i++) {
        float width, height, yaw = 0;
        const char *name;
        LcXZ p;
        if (i < COVER) {
            Cover o = g->obstacle[i];
            p = o.center;
            name = models[i];
            height = i < TREES ? 5.3f : o.height;
            width = i < TREES ? height : o.radius * 2;
            if (i < TREES && lc_prop(s, "earth", p.x, .007f, p.z, 0, 2.255f, 0x806d40)) {
                s->propHeight[s->props - 1] = .014f;
            }
        } else {
            int k = i - COVER;
            float along = (h + 2) * ((k % 5) * .5f - 1), outer = (k / 5 % 2 ? 1 : -1) * (h + 3.5f);
            p = k < 10 ? (LcXZ){along, outer} : (LcXZ){-outer, along};
            name = models[k % 2];
            width = height = (k % 2 ? 6.03f : 8.46f) * (.8f + k % 3 * .12f);
            yaw = k * 137.5f * LC_PI / 180;
        }
        // The boom handles trunks. Cull the overhanging crown if it encloses the camera.
        if (height > 2 &&
            blocked((Cover){p, .24f * width, height}, from, s->eye.y, eye->at, eye->y + .45f, 0, 0) &&
            s->eye.y > height * .43f && lc_dist(p, from) < width * .31f) {
            continue;
        }
        if (lc_prop(s, name, p.x, 0, p.z, yaw, width, height > 2 ? 0xc3c7be : 0xffffff)) {
            s->propHeight[s->props - 1] = height;
        }
    }
}
static void draw_bird(const Forest *g, const LcRound *r, LcScene *s, unsigned i) {
    const Bird *b = g->bird + i;
    LcXZ p = b->at;
    if (i != g->watch && !clear(g, (LcXZ){s->eye.x, s->eye.z}, s->eye.y, p, b->y + .3f, 0, 0)) {
        return;
    }
    float y = fmaxf(0, b->y - .07f * b->death) + .07f * sinf(LC_PI * b->walk);
    if (b->hp) {
        float x, y0, u, v;
        LcVec at = {p.x, y + .035f, p.z};
        LcVec edge = lc_vadd(at, (LcVec){cosf(s->yaw) * .52f, 0, sinf(s->yaw) * .52f});
        if (lc_project(s, at, &x, &y0) && lc_project(s, edge, &u, &v)) {
            float w = 2 * fabsf(u - x);
            lc_marker(&s->canvas, "ring", x, y0, w, w * lc_clamp(-sinf(s->pitch), .24f, 1), r->color[i],
                      i ? 175 : 245);
        }
    }
    if (b->shock) {
        lc_ring(s, b->impact.x, .045f, b->impact.z, 1.575f * (1 - b->shock / 25.f), .065f, 0x76eedc, 24);
    }
    if (b->peck > 9) {
        for (int k = -5; k <= 5; k++) {
            float a = lc_bearing(b->facing) + k * .16f;
            LcXZ u = lc_add(p, lc_mul(lc_forward(a - .08f), 1.1f)),
                 v = lc_add(p, lc_mul(lc_forward(a + .08f), 1.1f));
            lc_beam(s, u.x, u.z, v.x, v.z, y + .23f, .024f, .04f, 0xffefab);
        }
    }
    uint32_t color = b->flash ? (b->species == 2 ? 0x151010 : 0xff4d32) : 0xffffff;
    if (lc_prop(s, calls[b->species], p.x, y, p.z, lc_bearing(b->facing), 1.25f, color)) {
        float *w = s->propWeights[s->props - 1];
        if (!b->hp) {
            w[3] = fminf(1, b->death / 20.f);
        } else if (b->flight) {
            w[1] = .5f + .5f * cosf(r->time * 2 * LC_PI / .265f + i);
            w[2] = 1 - w[1];
        } else if (b->peck) {
            w[0] = sinf(LC_PI * b->peck / 18);
        } else if (b->meal) {
            w[0] = fabsf(sinf(b->meal * .21f));
        }
    }
    if (i != g->watch && b->hp) {
        lc_player_label(s, i, (LcVec){p.x, y + .66f, p.z});
    }
    if (!g->bird->hp || i == 0) {
        float x, top;
        if (!lc_project(s, (LcVec){p.x, y, p.z}, &x, &top)) {
            return;
        }
        for (int j = 0; j < 5; j++) {
            bool full = j < b->hp;
            lc_marker(&s->canvas, full ? "seed" : "husk", x + (j - 2) * 21, top + 46, 24, 24,
                      full && b->flash ? 0xff7044 : 0xffffff, full ? 255 : 183);
        }
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Forest *g = data;
    const Bird *b = g->bird + g->watch;
    lc_orbit(s, (LcVec){b->at.x, b->y + .45f, b->at.z}, atan2f(b->facing.x, -b->facing.z), -g->pitch,
             g->boom, 45 * LC_PI / 180);
    s->minimalHud = true;
    landscape(g, s);
    lc_sunlight(s, (LcVec){.51f, -1, -.27f}, (LcVec){1.39f, 1.24f, .89f}, (LcVec){.46f, .56f, .56f});
    lc_volume(s,
              (LcVolume){LC_MIST, {0, 1, 0}, {g->half * 1.6f, 5, g->half * 1.6f}, 0xabc07c, .008f, .002f});
    for (int i = -1; i <= 1; i++) {
        lc_sunbeam(s, (LcVec){g->half * i * .54f - 4, 10, 3 - g->half * i * .34f}, 12, 3.5f, .018f);
    }
    lc_motes(s, (LcVec){b->at.x, 1.8f, b->at.z}, (LcVec){7, 1.8f, 7}, r->tick, 0xffdc6d, .032f, .13f);
    for (unsigned i = 0; i < g->cap; i++) {
        Seed a = g->seed[i];
        if (!a.present) {
            continue;
        }
        if (lc_dist(a.at, b->at) < 6) {
            lc_beacon(s, lc_xyz(a.at, .33f), 0xffb326, .38f, .46f + .13f * sinf(r->time * 3 + i));
        }
        if (lc_prop(s, "acorn", a.at.x, .16f + sinf(r->time * 3 + i) * .035f, a.at.z,
                    r->time * .38f + i * .82f, 1,
                    (int)i == g->last && g->messageTicks > 26 ? 0xff3030 : 0xffffff)) {
            s->propTilt[s->props - 1] = .32f;
        }
    }
    unsigned live = 0;
    for (unsigned i = 0; i < r->count; i++) {
        draw_bird(g, r, s, i);
        live += g->bird[i].hp > 0;
    }
    LcCanvas *c = &s->canvas;
    lc_panel(c, 26, 25, 218, 79, 8, 0x0b1816, 218);
    lc_text(c, 43, 35, 188, 20, 0xffdda5, "%d HP    %u left", b->hp, live);
    float fill = b->charge ? 1 - b->charge / 150.f : b->flight ? b->flight / 180.f : 1;
    lc_panel(c, 43, 86, 180, 6, 2, 0x49534a, 255);
    lc_panel(c, 43, 86, 180 * fill, 6, 2, b->charge ? 0xf6b652 : 0x4cdcd5, 255);
    if (b->charge) {
        lc_text(c, 43, 62, 160, 15, 0xffbc79, "Recharge  %.1f s", b->charge / 60.f);
    } else {
        lc_text(c, 43, 62, 160, 15, 0xafffef, "Flight  %.1f s", 3 * fill);
    }
    lc_text(c, 596, 32, 130, 25, 0xffffff, "%.0f s", ceilf(fmaxf(0, 90 - r->time)));
    if (!g->bird->hp) {
        lc_panel(c, 437, 643, 406, 46, 5, 0x0b1816, 225);
        lc_text(c, 454, 657, 187, 17, 0xffdda5, "Watching    Tab");
        lc_name(c, 639, 657, 188, 17, 0xffffff, g->watch);
        return;
    }
    if (g->hold >= 11) {
        LcXZ goal = ground_target(g, b);
        uint32_t tint = can_dive(g, b, goal) ? 0x38ffe7 : 0xffac32;
        lc_ring(s, goal.x, .05f, goal.z, 1.575f, .056f, tint, 32);
        lc_ring(s, goal.x, .055f, goal.z, .21f, .05f, tint, 16);
    }
    if (b->flash) {
        for (int j = 0; j < 2; j++) {
            lc_panel(c, 1270 * j, 0, 10, 720, 0, 0xfb431f, 9 * b->flash);
        }
    }
    lc_panel(c, 635, 355, 10, 10, 5, 0x101412, 210);
    lc_panel(c, 637, 357, 6, 6, 3, 0xffffff, 255);
    if (b->meal || b->cool) {
        lc_panel(c, 589, 382, 102, 8, 2, 0x102021, 229);
        lc_panel(c, 590, 383, 100 * (1 - (b->meal ? b->meal : b->cool) / 45.f), 6, 2,
                 b->meal ? 0xffd14c : 0xffffff, 255);
    }
    if (g->messageTicks) {
        lc_panel(c, 570, 291, 140, 30, 4, 0x071412, 190);
        lc_text(c, 640 - 4.35f * strlen(g->message), 298, 138, 16,
                !strcmp(g->message, "HIT") ? 0x96ffcb : 0xffb98d, "%s", g->message);
    }
}
