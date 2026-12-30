static const float fov = 55 * LC_PI / 180;
static float lane_x(const LcRound *r, unsigned seat) { return (seat - (r->count - 1) * .5f) * 1.1f; }
static void chase(const LcRound *r, float distance, LcScene *s) {
    float yaw = r->practice ? 0 : r->aimX, p = r->practice ? 0 : lc_clamp(-r->aimY, -.349066f, .698132f);
    float span = 3.4f * cosf(p) - 2 * sinf(p);
    lc_camera(s, lane_x(r, 0) - span * sinf(yaw), .55f + 2 * cosf(p) + 3.4f * sinf(p),
              -distance + span * cosf(yaw), yaw, -atan2f(1.5f, 5.8f) - p, fov);
}
static void pint(LcScene *s, unsigned seat, float fill) {
    const float scale = 1.45f;
    LcVec base = {.035f, -.14f, .01f};
    lc_attach(s, seat, "RightHand", "stein", base, 0, scale, 0xffffff);
    if (fill > .001f) {
        if (lc_attach(s, seat, "RightHand", "lager", base, 0, scale, 0xffffff)) {
            s->propHeight[s->props - 1] = scale * fill;
        }
        base.y -= scale * .17f * (1 - fill);
        lc_attach(s, seat, "RightHand", "foam", base, 0, scale, 0xffffff);
    }
}
static void splats(const Lane *l, float x, float now, LcScene *s) {
    const Runner *p = &l->runner;
    for (unsigned k = 0; k < p->vomits && k < 16; ++k) {
        Spill v = l->pools[k];
        float t = now - v.time;
        float size = .38f * lc_smooth((t - .55f) / .28f);
        if (size > 0 && s->props < 126) {
            lc_prop(s, "puddle", x, .003f, -v.at, 3 * k, size, 0xf0ae25);
        }
        if (t > 1.4f) {
            continue;
        }
        for (int j = 0; j < 4; ++j) {
            float start = lc_clamp((t - .85f) / .55f, 0, 1), end = lc_clamp(t / .55f, 0, 1);
            LcVec prev = {0};
            for (int u = 0; u <= 10; ++u) {
                float a = start + (end - start) * u / 10;
                LcVec drop = {x + (.038f * j - .054f) * a + .03f * a * sinf(now * 10 + j + a * 8),
                              .91f * (1 - a * a), -p->progress - .34f - (v.at - p->progress - .34f) * a};
                if (u) {
                    lc_segment(s, prev, drop, .032f + .018f * a, j % 2 ? 0xffdb57 : 0xd3a21c);
                }
                prev = drop;
            }
        }
    }
    for (unsigned k = 0; k < l->prints && k < 32 && s->boxes < LC_BOXES - 64; ++k) {
        float step = l->foot[k];
        LcBox *mark =
            lc_box(s, x + copysignf(.084f, step), .001f, -fabsf(step), .077f, .007f, .125f, 0xf4bc27);
        if (mark) {
            mark->yaw = copysignf(.2f, step);
        }
    }
}
static void runner(const Lane *l, const LcRound *r, unsigned i, float time, float cheer, LcScene *s) {
    const Runner *p = &l->runner;
    const char *clip = p->drunk < 1 ? "raise_pint" : "idle";
    const char *face = p->nausea > .7f ? "hurt" : p->speed > 7 ? "focused" : "smile";
    float phase = time;
    float run = 0;
    if (p->penalty == SICK) {
        clip = "retch";
        phase = fminf(4.49f, 4.5f - p->remaining);
        face = "hurt";
    } else if (p->penalty == BURPING) {
        clip = "belch";
        phase = 1 - p->remaining;
        face = "closed-smile";
    } else if (cheer > 0 || l->lift > 0) {
        clip = "sip";
        phase = cheer > 0 ? cheer * .378f : l->lift;
    } else if (p->speed > 0) {
        run = lc_smooth((p->speed - 7) / 14);
        clip = p->drunk < 1 ? "carry_walk" : "walk";
        phase = l->gait;
        if (run >= 1) {
            clip = p->drunk < 1 ? "carry" : "run";
            phase *= .5f;
        }
    }
    float x = lane_x(r, i);
    lc_actor(s, i, x, 0, -p->progress, LC_PI, clip, phase);
    if (run > 0 && run < 1) {
        lc_blend_actor(s, i, p->drunk < 1 ? "carry" : "run", .5f * l->gait, run);
    }
    s->actor[i].scale = .76f;
    lc_face(s, i, face);
    if (p->drunk < 1 || l->lift > 0) {
        pint(s, i, 1 - p->drunk);
    }
}
static void street(const Mile *m, const LcRound *r, LcScene *s, float intro) {
    float t = intro < 0 ? r->time : intro;
    lc_sunlight(s, (LcVec){-.46f, -1, .58f}, (LcVec){1.35f, 1.19f, 1.03f}, (LcVec){.61f, .67f, .79f});
    lc_volume(s, (LcVolume){LC_MIST, {0, 2, -38}, {28, 7, 30}, 0xffe1bc, .005f, .002f});
    lc_motes(s, (LcVec){0, 2, -41}, (LcVec){9, 2, 1}, r->tick, 0xffcf20, .07f, -.82f);
    lc_prop(s, "street", 0, 0, 0, 0, 1, 0xffffff);
    lc_prop(s, "street2", 0, 0, 0, 0, 1, 0xffffff);
    for (int k = 0; k < 4; k++) {
        const char *fans[] = {"fans0", "fans1", "fans2", "fans3"};
        float bounce = fmaxf(0, sinf((6 + k * .35f) * t + k * 1.44f));
        lc_prop(s, fans[k], 0, .18f * bounce, 0, 0, 1, 0xffffff);
    }
    // The FBX includes the approach, finish aprons and curbs. The infill
    // sits below them and the running surface stops at their inner edges.
    lc_box(s, 0, -.29f, -20, 110, .1f, 240, 0x292e33);
    for (int n = 0; n < 10; n++) {
        float x = (n - 4.5f) * 2.3f;
        lc_box(s, x, .09f, 5.8f, 2.28f, .08f, .10f, 0x8fa4b0);
        lc_box(s, x, .92f, 5.8f, 2.28f, .08f, .10f, 0xc5d5da);
        for (int j = -5; j <= 5; j++) {
            lc_box(s, x + j * .215f, .49f, 5.8f, .044f, .84f, .06f, 0xa3b6c0);
        }
        lc_box(s, x, .55f, 5.72f, 1.48f, .41f, .08f, 0x204998);
        lc_box(s, x, .38f, 5.67f, 1.48f, .05f, .025f, 0xffd044);
    }
    lc_box(s, 0, -.08f, -20, 23, .1f, 41, 0x292e33);
    // Broken lane paint leaves the start, finish and spilled beer unobscured.
    for (unsigned j = 0; j <= r->count; ++j) {
        float x = lane_x(r, j) - .55f;
        for (int k = 0; k < 16; k++) {
            lc_box(s, x, -.024f, -1.25f - k * 2.5f, .034f, .003f, 1.36f,
                   j == 0 || j == r->count ? 0xffba43 : 0xa5aaae);
        }
    }
    lc_box(s, 0, -.021f, 0, 23, .014f, .35f, 0xffffff);
    lc_box(s, 0, -.021f, -40, 23, .014f, .35f, 0x33ff59);
    for (unsigned i = 0; i < r->count; i++) {
        float cheer = sinf(LC_PI * lc_clamp((intro - 3 - .55f * i + .22f) / 1.1f, 0, 1));
        runner(m->lane + i, r, i, t, cheer, s);
    }
    for (unsigned i = 0; i < r->count; i++) {
        splats(m->lane + i, lane_x(r, i), t, s);
    }
    s->nameplates = intro < 0;
    s->minimalHud = true;
}
static void gauge(LcCanvas *c, float y, float value, const char *title, uint32_t color) {
    lc_panel(c, 43, y, 281, 24, 4, 0x12212e, 238);
    lc_panel(c, 44, y + 1, value * 279, 22, 4, color, 230);
    lc_text(c, 54, y + 1, 221, 16, 0xffffff, "%s", title);
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Mile *m = data;
    const Lane *l = m->lane;
    const Runner *p = &l->runner;
    street(m, r, s, -1);
    chase(r, p->progress, s);
    if (m->winner >= 0) {
        float age = r->time - m->reveal;
        unsigned i = m->winner;
        LcVec at = {lane_x(r, i), .83f, -m->lane[i].runner.progress};
        lc_orbit(s, at, LC_PI + .45f * sinf(age), -.05f, 2.32f, fov);
        if (age < r->dt * 1.1f) {
            lc_burst(s, LC_BLAST, at.x, at.y, at.z, r->color[i], i);
        }
        s->nameplates = false;
        lc_name(&s->canvas, 515, 550, 250, 29, 0xffffff, i);
        return;
    }
    char title[48];
    LcCanvas *c = &s->canvas;
    lc_panel(c, 26, 22, 315, 225, 9, 0x0c1422, 218);
    lc_heading(s, "%.0f / 500 m    %.1f km/h", p->progress * 12.5f, p->speed);
    lc_text(c, 43, 35, 214, 21, 0xf8faff, "%.0f / 500 m", p->progress * 12.5f);
    lc_text(c, 248, 37, 82, 18, 0xf4de9b, "%.0f s", ceilf(fmaxf(0, 90 - r->time)));
    snprintf(title, sizeof title, "Beer drunk    %.0f%%", 100 * p->drunk);
    gauge(c, 73, p->drunk, title, 0xb17913);
    snprintf(title, sizeof title, "Nausea    %u vomits", p->vomits);
    gauge(c, 105, p->nausea, title, 0xb93836);
    gauge(c, 137, p->stomach, "Stomach", 0x438652);
    snprintf(title, sizeof title, "Speed    %.1f km/h", p->speed);
    gauge(c, 169, p->speed / 50, title, 0x3569ae);
    const char *status = p->penalty == SICK              ? "VOMITING"
                         : p->penalty == BURPING         ? "BURPING"
                         : p->penalty                    ? "BRAKING"
                         : p->drunk >= 1                 ? "Pint empty   /   W to run"
                         : l->drinking                   ? "Drinking   /   Keep holding E"
                         : l->action == DRINK            ? "Slowing down   /   Hold E"
                         : p->speed <= 7 && p->speed > 0 ? "Walking   /   Hold E to drink"
                         : p->speed > 0                  ? "Running   /   Hold E to drink"
                                                         : "Hold E to drink";
    lc_text(c, 43, 205, 280, 17, 0xffe8a6, "%s", status);
}
static LcPregameTiming intro_timing(const LcPregameContext *c) {
    return lc_pregame_timing(5 + .55f * c->round_info.count, 0);
}
static void intro_draw(const void *data, const LcPregameContext *c, const LcPresentationTime *time,
                       LcScene *s, LcPresentationOverlay *o) {
    (void)data;
    (void)o;
    LcRound frame = lc_pregame_round(c);
    const LcRound *r = &frame;
    Mile m = {0};
    float t = time->elapsed, first = lane_x(r, 0), last = -first;
    street(&m, r, s, t);
    if (c->reduced_motion) {
        chase(r, 0, s);
        return;
    }
    float span = r->count * .55f, fly = lc_smooth(t / 3), orbit = lc_smooth((t - 3 - span) / 2);
    float x = first * fly + (last - first) * (lc_clamp((t - 3) / span, 0, 1) - orbit);
    float dist = 2.8f + .6f * orbit, angle = LC_PI * orbit;
    LcVec eye = {x + dist * sinf(angle), 5 - 3.55f * fly + 1.1f * orbit,
                 -44 * (1 - fly) - dist * cosf(angle) * fly};
    LcVec target = {x, .55f * fly + .5f * orbit, -40 * (1 - fly) - 2.4f * orbit};
    lc_look_at(s, eye, target, fov);
}
