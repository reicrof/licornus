static void marble(LcScene *s, const Ball *b, const LcRound *r, unsigned i, float angle, float zoom) {
    LcXZ p = lc_rotate(b->respawn ? b->broken : b->at, angle);
    float age = r->time - b->lastHit;
    if (b->respawn) {
        if (age < .65f) {
            for (int j = 0; j < 18; ++j) {
                float d = age * (2 + j % 5);
                lc_box(s, p.x + d * sinf(j * 2.4f), .65f + age * (4 - 8 * age), p.z + d * cosf(j * 2.4f),
                       .17f, .15f, .17f, j % 3 ? r->color[i] : 0xffffff);
            }
            if (age < r->dt * 1.1f) {
                lc_burst(s, LC_SPARK, p.x, .6f, p.z, r->color[i], i + r->tick);
            }
        }
        return;
    }
    unsigned color = b->hits == 0             ? 0xe8faff
                     : b->hits == 1           ? 0xffac18
                     : sinf(r->time * 14) < 0 ? 0xff2222
                                              : 0xff8877;
    float stroke = fmaxf(.044f, zoom / 325);
    lc_band(s, (LcVec){p.x, .55f, p.z}, .55f + stroke * .35f, stroke, .055f, color, 16, 0, 0);
    lc_prop(s, "marble", p.x, .56f, p.z, b->spin, ball_radius, r->color[i]);
    if (!r->practice) {
        lc_player_label(s, i, (LcVec){p.x, 1.2f, p.z});
    }
    for (int j = 0; j < b->hits * 2; ++j) {
        LcXZ a = lc_add(p, lc_mul(lc_forward(j * 1.82f + b->spin), .46f));
        LcXZ mid = lc_add(p, lc_mul(lc_forward(j * 1.82f + b->spin + .48f), .29f));
        lc_beam(s, a.x, a.z, mid.x, mid.z, 1.12f, .064f, .02f, 0x14202c);
        lc_beam(s, mid.x, mid.z, p.x, p.z, 1.12f, .064f, .02f, 0x14202c);
    }
    if (age < .18f) {
        lc_band(s, (LcVec){p.x, .8f, p.z}, .8f + age * 3, .10f, .05f, 0x2fffff, 12, 2, 0xffffff);
    }
    if (b->still > 0) {
        for (int j = 0; j < 16 * b->still / 5; ++j) {
            LcXZ a = lc_add(p, polar(j * LC_PI / 8, .86f));
            lc_box(s, a.x, .36f, a.z, .15f, .1f, .15f, 0x64ffbd);
        }
    }
}
static void draw(const void *state, const LcRound *r, LcScene *s) {
    const Race *race = state;
    const Course *c = &race->course;
    const Maze *m = &c->maze;
    float zoom = r->practice ? 11.f : 2 * (m->outer + 3);
    lc_camera(s, 0, 32, 0, 0, -LC_PI * .5f, .8f);
    s->orthoHeight = zoom;
    s->blackStage = s->boardView = true;
    lc_box(s, 0, -.65f, 0, 320, .2f, 240, 0x060b13);
    if (r->practice) {
        lc_box(s, 0, -.25f, 0, 12.4f, .5f, 9.4f, 0x4a586c);
    } else {
        lc_prop(s, "board", 0, 0, 0, 0, zoom - 4, 0x46566a);
    }
    lc_box(s, c->goal.x, .02f, c->goal.z, 2.3f, .04f, 2.3f, 0xe5ffe9);
    lc_box(s, c->goal.x, .05f, c->goal.z, 2, .05f, 2, 0x30ff68);
    unsigned first = s->boxes;
    for (unsigned i = 0; i < c->count; ++i) {
        Wall w = c->wall[i];
        lc_beam(s, w.a.x, w.a.z, w.b.x, w.b.z, .7f, thickness, 1.4f, 0x89b9de);
    }
    if (!r->practice) {
        lc_radial_copies(s, first, m->sectors);
    }
    unsigned players = r->practice ? 1 : r->count;
    for (unsigned i = 0; i < players; ++i) {
        marble(s, race->ball + i, r, i, i * 2 * LC_PI / players, zoom);
    }
    const Ball *me = race->ball;
    if (r->practice) {
        lc_heading(s, "Reach the green square");
    } else {
        lc_heading(s, "Ball Race     %d s", (int)ceilf(fmaxf(0, 60 - r->time)));
    }
    if (me->respawn) {
        lc_detail(s, "Respawning in %.1f s", me->respawn - r->time);
    } else if (me->still) {
        lc_detail(s, "Repairing     %.1f s", 5 - me->still);
    } else {
        lc_detail(s, "%d hits left", 3 - me->hits);
    }
    lc_meter(s, me->respawn ? 0 : (3 - me->hits + me->still / 5) / 3);
}
