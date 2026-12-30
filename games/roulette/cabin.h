#pragma once
static const float closeFov = .485f;
static float bearing(const Table *t, int i) { return i < 0 ? 0 : -2 * LC_PI * t->p[i].seat / t->n; }
static LcVec at(float yaw, float x, float y, float z) { return lc_xyz(lc_rotate((LcXZ){x, z}, yaw), y); }
static float turn(const Table *t, float to, float from) {
    float angle = to - from;
    if (t->reversed && angle < 0) {
        angle += 2 * LC_PI;
    }
    if (!t->reversed && angle > 0) {
        angle -= 2 * LC_PI;
    }
    return angle;
}
static void lodge(LcScene *s, float now) {
    s->minimalHud = s->blackStage = true;
    lc_sunlight(s, (LcVec){-.42f, -1, -.36f}, (LcVec){1.38f, 1.12f, .87f}, (LcVec){.63f, .59f, .64f});
    lc_prop(s, "lodge", 0, 0, 0, 0, 1, 0xffffff);
    lc_prop(s, "forest", 0, 0, 0, 0, 1, 0x9eacc8);
    for (int i = 0; i < 24; i++) {
        float a = i * LC_PI / 12, d = 11 + i % 3 * 2;
        lc_prop(s, "tree", d * sinf(a), 0, d * cosf(a), a, 1.2f + .25f * (i % 3), 0x253138);
    }
    for (int side = 0; side < 4; side++) {
        float a = side * LC_PI / 2;
        lc_prop(s, "wall", 0, 0, 0, a, 1, 0xb2998a);
        unsigned seed = 4719u + side;
        for (int i = 0; i < 160; i++) {
            float x = lc_draw(&seed, 1200) * .01f - 6, y = lc_draw(&seed, 560) * .01f,
                  z = 8 + lc_draw(&seed, 250) * .01f;
            float age = fmodf(y + .7f * now, 5.6f), size = .025f + .001f * lc_draw(&seed, 41);
            LcVec p = at(a, x + age * .17f, 5.35f - age, z);
            lc_box(s, p.x, p.y, p.z, size, size, size, 0xdde5ef);
        }
    }
}
static float lean(const Table *t, int i) {
    if (t->phase != MOVE) {
        return 0;
    }
    float age = t->tick - t->start;
    if (t->previous < 0) {
        return i == t->holder ? 1 - lc_smooth(age / 54) : 0;
    }
    if (i == t->previous) {
        return lc_smooth(age / 21) * (1 - lc_smooth((age - 24) / 24));
    }
    if (i == t->holder) {
        return lc_smooth((age - 50) / 22) * (1 - lc_smooth((age - 72) / 48));
    }
    return 0;
}
static void seats(const Table *t, LcScene *s, float now) {
    for (int i = 0; i < t->n; i++) {
        const Player *p = t->p + i;
        float a = bearing(t, i), l = lean(t, i);
        LcVec point = at(a, 0, 0, -3.9f);
        lc_prop(s, "chair", point.x, 0, point.z, a, 1, 0xffffff);
        const char *pose = "rest", *face = "smug";
        float phase = now + i * .15f;
        if (p->eliminated) {
            int age = t->tick - p->death;
            pose = "slump";
            phase = lc_smooth(age / 40.f) * .998f;
            face = "dead";
            if (p->lost) {
                lc_hide_region(s, i, LC_HEAD);
                s->bloodyCuts = true;
            }
            if (age >= 0 && age < 18 && !(age % 3)) {
                lc_burst(s, LC_BLOOD, point.x, 1.91f, point.z, 0x841923, i * 100 + age);
            }
            LcVec spot = at(a, -.13f, .998f, -2.84f);
            lc_prop(s, "stain", spot.x, spot.y, spot.z, a, .25f * lc_smooth(age / 20.f), 0xffffff);
        } else if (t->phase == FINISH && t->alive == 1 && t->tick - t->start > 72) {
            pose = "celebrate";
            face = "smile";
            lc_attach(s, i, "RightHand", "bottle", (LcVec){0, .065f, .05f}, 0, 1.15f, 0xffffff);
            lc_attach(s, i, "LeftHand", "glass", (LcVec){0, .04f, .05f}, 0, 1.13f, 0xffffff);
        } else if (i == t->holder || l > 0 ||
                   (t->phase == MOVE && i == t->previous && t->tick - t->start < 24)) {
            if (l > 0) {
                bool releasing = i == t->previous ? t->tick - t->start > 24
                                                  : t->previous >= 0 && t->tick - t->start < 72;
                pose = releasing ? "reach" : "place";
                phase = l * .998f;
            } else {
                pose = "aim";
            }
            face = loaded(t) * 2 >= t->capacity - t->used ? "crying" : p->streak ? "unimpressed" : "smug";
        }
        lc_actor(s, i, point.x, .03f, point.z, a, pose, phase);
        s->actor[i].scale = 1.2f;
        lc_face(s, i, face);
    }
}
static void revolver(LcScene *s, LcVec p, float yaw, float roll, float pitch) {
    if (lc_prop(s, "gun", p.x, p.y, p.z, yaw, .66f, 0xffffff)) {
        lc_prop_angles(s, pitch, roll, true);
    }
}
static LcVec table_grip(float angle) { return at(angle, -.41f, 1.043f, -2.93f); }
static LcVec grip(float angle) { return at(angle, -.624f, 1.777f, -3.77f); }
static void handoff(const Table *t, LcScene *s, float a, float age) {
    LcVec pos;
    if (t->previous < 0) {
        float f = lc_smooth(age / 54.f);
        pos = lc_vlerp((LcVec){0, 1.05f, -.25f}, grip(a), f);
        pos.y += sinf(f * LC_PI) * .24f;
        revolver(s, pos, -.436f + (1.68f + .436f) * f, LC_PI * .5f * (1 - f), 0);
        return;
    }
    float b = bearing(t, t->previous), delta = turn(t, a, b);
    float slide = lc_smooth((age - 24) / 48), pick = lc_smooth((age - 72) / 48);
    bool drop = t->p[t->previous].eliminated;
    float down = lc_smooth(age / (drop ? 24 : 18));
    float push = drop ? 0 : -.05236f * down * (1 - lc_smooth((age - 18) / 6));
    float yaw = b + delta * slide + push, flat = down - pick;
    pos = lc_vlerp(grip(b), table_grip(yaw), down);
    pos = lc_vlerp(pos, grip(a), pick);
    pos.y += sinf(pick * LC_PI) * .08f;
    revolver(s, pos, yaw + 1.68f * (1 - flat), flat * LC_PI * .5f, 0);
    float cam = b + delta * lc_smooth((age - 10) / 94), wide = lc_smooth(age / 24) * (1 - pick);
    lc_look_at(s, (LcVec){0, 1.85f, 0}, at(cam, -.34f * wide, 2.06f - .85f * wide, -3.9f + .99f * wide),
               closeFov + .214f * wide);
}
static void present(const Table *t, const LcRound *r, LcScene *s) {
    float now = t->tick / 60.f, a = bearing(t, t->holder), age = t->tick - t->start;
    lodge(s, now);
    seats(t, s, now);
    lc_heading(s, "Roulette");
    lc_look_at(s, (LcVec){0, 1.85f, 0}, at(a, 0, 2.06f, -3.9f), closeFov);
    if (t->phase == DRAFT) {
        revolver(s, (LcVec){0, 1.05f, -.25f}, -.436f, LC_PI * .5f, 0);
        return;
    }
    if (t->phase == MOVE) {
        handoff(t, s, a, age);
        return;
    }
    if (t->phase == FINISH && age >= 72) {
        float f = lc_smooth((age - 72) / 84);
        float newAngle = a + remainderf(bearing(t, t->winner) - a, LC_PI * 2) * f;
        lc_look_at(s, at(newAngle, 0, 1.85f + .12f * f, .45f * f), at(newAngle, 0, 2.06f - .29f * f, -3.9f),
                   closeFov + f * (.90757f - closeFov) + sinf(f * LC_PI) * .31416f);
        revolver(s, (LcVec){0, 1.05f, -.25f}, -.436f, LC_PI * .5f, 0);
        return;
    }
    float shot = t->tick - t->shotAt, panic = loaded(t) * 2 >= t->capacity - t->used ? .052f : .0044f;
    float recoil = expf(-shot * .23f);
    if (shot < 39 && t->fatal) {
        float shock = lc_clamp(1 - shot / 39, 0, 1);
        s->yaw += .0314f * sinf(5 * shot) * shock;
        s->pitch += .027f * cosf(7 * shot) * shock;
        s->eye.y += .025f * shock * sinf(4 * shot);
    }
    LcVec pos = grip(a);
    pos.y += .2f * panic * sinf(now * 34);
    revolver(s, pos, a + 1.68f + panic * cosf(now * 41), 0,
             panic * sinf(now * 32) - recoil * (t->fatal ? .46f : .09f));
    (void)r;
}
static LcPregameTiming intro_timing(const LcPregameContext *c) {
    (void)c;
    return lc_pregame_timing(9, 0);
}
static void intro_draw(const void *data, const LcPregameContext *c, const LcPresentationTime *time,
                       LcScene *s, LcPresentationOverlay *o) {
    (void)data;
    (void)o;
    LcRound r = lc_pregame_round(c);
    Table t;
    initialize(&t, &r, NULL);
    t.tick = time->elapsed * 60;
    present(&t, &r, s);
    if (c->reduced_motion) {
        return;
    }
    float k = lc_clamp(time->elapsed / 9, 0, 1);
    const float x[] = {0, .32f, .55f, .8f, 1};
    const LcVec eye[] = {{-10, 3.8f, -11},
                         {-1.25f, 2.95f, -8.5f},
                         {-1.25f, 2.95f, -5.1f},
                         {-.6f, 1.75f, -1.4f},
                         {0, 1.85f, 0}};
    const LcVec angles[] = {
        {3.816f, -.2f, 65}, {LC_PI, 0, 56}, {2.87f, -.36f, 48}, {2.68f, -.5f, 38}, {0, .054f, 27.79f}};
    int i = k < .32f ? 0 : k < .55f ? 1 : k < .8f ? 2 : 3;
    float dt = x[i + 1] - x[i], u = (k - x[i]) / dt;
    LcVec speed = {0, 0, 3.4f / .23f};
    LcVec travel[] = {{0}, speed, speed, lc_vmul(lc_vsub(eye[4], eye[2]), 1 / .45f), {0, 0, 0}};
    LcVec spin[5] = {{0}};
    for (int j = 1; j < 4; j++) {
        spin[j] = lc_vmul(lc_vsub(angles[j + 1], angles[j - 1]), 1 / (x[j + 1] - x[j - 1]));
    }
    s->eye = lc_hermite(eye[i], eye[i + 1], travel[i], travel[i + 1], dt, u);
    LcVec rot = lc_hermite(angles[i], angles[i + 1], spin[i], spin[i + 1], dt, u);
    s->yaw = rot.x;
    s->pitch = rot.y;
    s->fov = rot.z * LC_PI / 180;
}
