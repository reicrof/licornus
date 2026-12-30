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
    if (lc_dot(b->velocity, b->velocity) > 2 && !(r->tick % 2)) {
        lc_emit(s, lc_xyz(p, .31f), r->color[i], r->tick * 31 + i,
                (LcParticles){.count = 1,
                              .radius = .24f,
                              .endRadius = .035f,
                              .life = .29f,
                              .velocity = {0, .16f, 0},
                              .opacity = .68f});
    }
    lc_band(s, (LcVec){p.x, .55f, p.z}, .55f + stroke * .35f, stroke, .055f, color, 16, 0, 0);
    lc_prop(s, "marble", p.x, .56f, p.z, 0, ball_radius, r->color[i]);
    if (!r->practice) {
        lc_player_label(s, i, (LcVec){p.x, 1.2f, p.z});
    }
    // Geodesic cracks follow the same material points around the marble.
    // The sphere depth-tests their far side. Branch in opposite hemispheres
    // on the second impact so damage remains legible while rolling.
    LcVec forward = lc_vcross(b->right, b->up);
    for (int j = 0; j < b->hits * 2; ++j) {
        LcVec last = {0};
        for (int k = 0; k <= 6; k++) {
            float arc = .22f * k, turn = j * 2.59f + (k % 2 ? .13f : -.07f);
            LcVec tangent = lc_vadd(lc_vmul(b->right, cosf(turn)), lc_vmul(forward, sinf(turn)));
            LcVec d = lc_vadd(lc_vmul(b->up, (j < 2 ? 1 : -1) * cosf(arc)), lc_vmul(tangent, sinf(arc)));
            LcXZ xz = lc_rotate((LcXZ){d.x, d.z}, angle);
            LcVec at = {p.x + xz.x * ball_radius, .56f + d.y * ball_radius, p.z + xz.z * ball_radius};
            if (k) {
                lc_segment(s, last, at, .062f - .003f * k, 0x14202c);
            }
            last = at;
        }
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
        lc_prop(s, "board", 0, 0, 0, 0, zoom - 4, 0x182e46);
    }
    lc_box(s, c->goal.x, .02f, c->goal.z, 2.3f, .04f, 2.3f, 0xe5ffe9);
    lc_box(s, c->goal.x, .05f, c->goal.z, 2, .05f, 2, 0x30ff68);
    LcVec target = lc_xyz(c->goal, .33f);
    float pulse = .5f + .5f * sinf(4 * r->time);
    lc_halo(s, target, (LcVec){4, 1.25f, 4}, 0x11ed91, .29f + .13f * pulse);
    lc_band(s, target, 1.82f + .19f * pulse, .086f, .018f, 0x65f9cf, 28, 7, 0xf4ffff);
    lc_motes(s, target, (LcVec){1.15f, .1f, 1.15f}, r->tick, 0xb2ffce, .09f, .48f);
    // The board is orthographic. Stroke its collision segments at display
    // resolution so curves have analytic coverage even when only 2 px wide.
    float scale = 720 / zoom;
    for (unsigned i = 0; i < c->count; ++i) {
        Wall w = c->wall[i];
        lc_stroke(&s->plot, 640 + w.a.x * scale, 360 + w.a.z * scale, 640 + w.b.x * scale,
                  360 + w.b.z * scale, thickness * scale, 0x91cbea, 255, 0);
    }
    if (!r->practice) {
        s->plotSectors = m->sectors;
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
