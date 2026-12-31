// Doors pivot at their outer hinge, with planks and steel edging in the same
// frame.
static void door(LcScene *s, float radius, float angle, float open) {
    float sn = sinf(angle), cs = cosf(angle), tilt = -open * LC_PI * .5f;
    for (int k = 0; k < 9; k++) {
        bool rail = k >= 5 && k < 7, end = k >= 7;
        float lateral = rail ? (k == 5 ? -.667f : .667f) : end ? 0 : (k - 2) * .255f;
        float hinge = .57f + (end ? (k == 7 ? -.55f : .55f) : 0);
        float dist = radius + .57f - hinge * cosf(tilt);
        LcBox *b = lc_box(s, dist * sn + lateral * cs, hinge * sinf(tilt) - .057f, dist * cs - lateral * sn,
                          rail  ? .064f
                          : end ? 1.4f
                                : .242f,
                          .11f, end ? .065f : 1.052f, k >= 5 ? 0x999ba1 : (k % 2 ? 0x8d5027 : 0x724323));
        if (b) {
            b->yaw = angle;
            b->tilt = tilt;
        }
    }
}

static void burst(LcScene *s, float x, float z, float time, unsigned color, bool sparks) {
    for (int i = 0; i < (sparks ? 22 : 108); i++) {
        float a = i * 2.4f, t = sparks ? time : fmodf(time + i * .023f, 2.2f);
        float dist = t * (.32f + .31f * (i % 7));
        float h = sparks ? -3.6f + t * (11 + i % 5) - 14 * t * t : 4.7f - t * t;
        LcBox *b = lc_box(s, x + dist * sinf(a), h, z + dist * cosf(a), .065f, .128f, .025f,
                          sparks  ? (i % 2 ? 0xff6c18 : 0xffcc35)
                          : i % 3 ? color
                                  : 0xffd953);
        if (b) {
            b->yaw = t * 5 + a;
            b->tilt = a + t * 8;
        }
    }
}

static void stage_draw(const void *data, const LcRound *r, LcScene *s, float story) {
    const Counter *c = data;
    float elapsed = c->locked ? r->time - c->endTime : 0;
    float t = fmaxf(0, c->locked ? c->endTime : r->time);
    float orbit = (t < 1 ? t * t * .5f : t - .5f) * LC_PI / 60;
    float step = 2 * LC_PI / r->count;
    float radius = fmaxf(2.05f, .9f / sinf(.5f * step)), edge = radius - .45f;
    float winnerAngle = step * c->last - 2.25f;
    float wx = radius * sinf(winnerAngle), wz = radius * cosf(winnerAngle);
    float close = lc_smooth((elapsed - 5) * .8f);
    float yaw = orbit + fmaxf(0, elapsed - 5) * 1.34f;
    float pitch = .7854f - .58f * close;
    float dist = 13;
    lc_orbit(s, (LcVec){wx * close, r->practice ? .60f : .86f, wz * close}, yaw, -pitch, dist, .77f);
    s->orthoHeight = (1 - close) * (radius * 1.69f + (r->practice ? 4.65f : 3.7f)) + close * 3.12f;
    if (story >= 0) {
        float rise = lc_smooth((story - 4) * .5f);
        float pan = (story - 6) * .37f;
        float elevation = .074f + rise * (pitch - .074f);
        float pivot = .96f - .10f * rise;
        lc_orbit(s, (LcVec){0, pivot, 0}, pan, -elevation, dist, .77f);
        s->orthoHeight = 3.46f + (s->orthoHeight - 3.46f) * rise;
        LcBox *backdrop = lc_box(s, 26 * sinf(pan), 0, -26 * cosf(pan), 90, 64, .2f, 0x010101);
        if (backdrop) {
            backdrop->yaw = -pan;
        }
    }
    s->blackStage = true;
    s->nameplates = elapsed < 5 && story < 0;
    lc_box(s, 0, -15, 0, 240, .1f, 240, 0x010101);
    float age = c->hits ? r->time - c->player[c->last].press : 2;
    float travel = lc_clamp((age - .075f) / .045f, 0, 1) * lc_clamp((.20f - age) / .08f, 0, 1);
    // The base origin is its bottom. The cap is centered on its own pivot.
    // Lower both sections out of the winner's orbit during the reveal.
    float height = 1.025f - .114f * travel - close * 1.75f;
    s->clickCenter = (LcVec){0, height + .12f, 0};
    s->clickRadius = edge;
    lc_radial_prop(s, "base", -close * 1.75f, edge / 1.6f, 0xbd802e);
    lc_radial_prop(s, "cap", height, edge / 1.6f, c->hits ? r->color[c->last] : 0xffc249);
    for (unsigned i = 0; i < r->count; i++) {
        float angle = step * i - 2.25f, x = radius * sinf(angle), z = radius * cosf(angle);
        float dt = c->player[i].taps ? r->time - c->player[i].press : 2;
        unsigned order = (i + r->count - c->last) % r->count;
        float drop = order && c->locked ? elapsed - door_at(order, r->count) : 0;
        door(s, radius, angle, lc_clamp(drop * 4, 0, 1));
        if (drop > .8f && drop < 1.62f) {
            burst(s, x, z, drop - .8f, 0, true);
        }
        if (drop > .28f && drop < 4 && r->tick % 15 == i % 15) {
            lc_burst(s, LC_FIRE, x, -1.86f, z, 0xff630e, r->tick + i);
        }
        if (drop > .8f && elapsed < 7 && r->tick % 25 == i % 25) {
            lc_burst(s, LC_SMOKE, x, -.25f, z, 0x56505c, r->tick + i);
        }
        if (lc_crossed(drop, .80f, r->dt)) {
            lc_burst(s, LC_BLAST, x, -2, z, 0xff640d, i + 34);
        }
        if (drop > .99f) {
            continue;
        }
        float fall = fmaxf(0, drop - .14f);
        // Let the weight shift and recovery finish instead of compressing the clip
        // into 75 ms.
        lc_actor(s, i, x, -8 * fall * fall, z, angle + LC_PI, dt < .4f ? "button_press" : "idle",
                 dt < .4f ? dt : r->time);
        if (dt < .4f) {
            lc_face(s, i, "focused");
        }
        for (int j = 0; j < 5 && j < c->player[i].taps; j++) {
            float contact = r->time - c->player[i].trail[j] - .11f;
            if (contact < 0 || contact >= .36f) {
                continue;
            }
            float px = (edge - .22f) * sinf(angle), pz = (edge - .22f) * cosf(angle);
            if (contact < r->dt) {
                lc_burst(s, LC_SPARK, px, height + .17f, pz, r->color[i], r->tick + i);
            }
            lc_ring(s, px, height + .14f, pz, .045f + contact * 1.72f, .031f, r->color[i], 14);
            float y = height + .23f + contact * 1.7f;
            float dx = .145f * cosf(yaw), dz = .145f * sinf(yaw);
            LcBox *bar = lc_box(s, px, y, pz, .17f, .038f, .029f, 0xffffff);
            if (bar) {
                bar->yaw = -yaw;
            }
            lc_box(s, px, y, pz, .04f, .18f, .04f, 0xffffff);
            lc_box(s, px + dx, y, pz + dz, .044f, .18f, .04f, 0xffffff);
        }
    }
    if (elapsed >= 5) {
        if (lc_crossed(elapsed, 5, r->dt)) {
            lc_burst(s, LC_BLAST, wx, 1.21f, wz, r->color[c->last], c->target);
        }
        lc_prop(s, "crown", wx, 1.728f, wz, winnerAngle, .73f, 0xffce49);
        burst(s, wx, wz, elapsed - 5, r->color[c->last], false);
    }
    lc_heading(s, "%d of %d presses", c->hits, c->target);
    if (c->locked) {
        lc_detail(s, elapsed < 5 ? "Last press locked" : "Winner crowned");
    } else {
        unsigned local = r->localPlayer < r->count ? r->localPlayer : 0;
        const Player *p = &c->player[local];
        lc_detail(s, "%d s remaining    /    %d charges", (int)ceilf(60 - r->time), p->charges);
        lc_charges(s, p->charges, 5, 1 - (p->next - r->time) / c->interval);
    }
    lc_meter(s, c->target > 0 ? (float)c->hits / c->target : 0);
}

static void draw(const void *data, const LcRound *r, LcScene *s) { stage_draw(data, r, s, -1); }
static LcPregameTiming intro_timing(const LcPregameContext *c) {
    (void)c;
    return lc_pregame_timing(6, 0);
}
static void intro_begin(void *data, const LcPregameContext *c, LcPrepPhase phase) {
    (void)phase;
    LcRound r = c->round_info;
    initialize(data, &r, c);
}
static void intro_draw(const void *data, const LcPregameContext *c, const LcPresentationTime *t, LcScene *s,
                       LcPresentationOverlay *o) {
    (void)o;
    stage_draw(data, &c->round_info, s, c->reduced_motion ? 5.99f : t->elapsed);
}
