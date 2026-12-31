#pragma once
static const float radians = LC_PI / 180;
static float span(int n) { return fmaxf(3.4f, .85f * n); }
static LcVec rope_point(float half, LcVec center, int index) {
    float x = (half + 2.75f) * (index - 48) / 48;
    float t = lc_smooth((fabsf(x) - half) / 2.75f);
    return (LcVec){x, center.y + ((float)pivot - center.y) * t, center.z * (1 - t)};
}
static LcVec rope_at(double t) {
    double angle = tau * cycles(t);
    return (LcVec){0, pivot + radius * cos(angle), radius * sin(angle)};
}
static void frame(LcScene *s, int n) {
    float a = 40 * radians, b = 30 * radians, d = span(n) + 2.75f;
    float horizontal = cosf(a) * d + sinf(a) * 2.5f;
    float vertical = sinf(b) * (sinf(a) * d + cosf(a) * 2.5f) + cosf(b) * 2.65f;
    lc_orbit(s, (LcVec){0, 2.1f, 0}, -a, -b, 24, 58 * radians);
    s->orthoHeight = 2 * (.45f + fmaxf(vertical, horizontal * 9 / 16));
}
static void fire(LcScene *s, int n, int tick, double t) {
    float half = span(n);
    LcVec center = rope_at(t), a = rope_point(half, center, 0);
    for (int i = 1; i <= 96; i++) {
        LcVec b = rope_point(half, center, i);
        LcBox *core = lc_segment(s, a, b, .16f, 0xff7721);
        if (core) {
            core->size.z += .059f;
            lc_emission(s, 4.5f);
        }
        a = b;
    }
    for (int i = 0; i < 4; i++) {
        float x = half * (.5f * i - .75f);
        lc_point_light(s, (LcPointLight){.at = {x, center.y + .55f, center.z},
                                         .color = {1, .36f, .08f},
                                         .intensity = 3.8f + .35f * sinf(t * 19 + i * 3),
                                         .radius = 7,
                                         .shadow = i == 1 || i == 2});
    }
    // Integrate emission in fixed ticks. Sampling never touches the gameplay RNG.
    unsigned seed = 1777777u * (unsigned)(tick + 1);
    unsigned rate = 180 + 24 * n;
    int flames = (tick % 60 + 1) * rate / 60 - (tick % 60) * rate / 60;
    for (int j = 0; j < flames; j++) {
        LcVec point = rope_point(half, center, 1 + lc_draw(&seed, 95));
        LcVec v = {.001f * lc_draw(&seed, 301) - .15f, .6f + .001f * lc_draw(&seed, 901),
                   .001f * lc_draw(&seed, 301) - .15f};
        lc_emit(s, point, 0xff8721, seed,
                (LcParticles){.count = 1,
                              .life = .42f,
                              .radius = .115f,
                              .endRadius = .002f,
                              .velocity = v,
                              .opacity = .7f});
        if (j % 7 == 0) {
            lc_emit(s, point, 0xffd260, seed + 91,
                    (LcParticles){.count = 1, .life = .8f, .radius = .024f, .velocity = lc_vmul(v, 2.5f)});
        }
    }
}
static void avatar(LcScene *s, const Match *g, const LcRound *r, int i, double t) {
    const Jumper *p = g->p + i;
    bool alive = p->out < 0;
    float x = 1.7f * (i - (g->n - 1) * .5f);
    double age = t - p->last;
    float y = alive ? (float)height(age) : .08f;
    bool jumping = alive && age >= 0 && age < air;
    if (lc_prop(s, "ring", x, .018f, 0, 0, .45f, r->color[i])) {
        s->propHeight[s->props - 1] = .028f;
    }
    lc_actor(s, i, x, y, 0, 0, jumping ? "skip" : "idle", jumping ? age : t);
    if (!alive) {
        s->actorPitch[i] = 85 * radians * lc_smooth(3 * (t - p->eliminated));
        if (g->tick == p->flash) {
            lc_emit(s, (LcVec){x, .38f, 0}, 0xffab35, 96 + i + g->tick,
                    (LcParticles){
                        .count = 30, .life = .65f, .radius = .065f, .velocity = {0, 2, 0}, .spread = .62f});
        }
    }
    float px, py;
    if (!lc_project(s, (LcVec){x, 2.18f + y, 0}, &px, &py)) {
        return;
    }
    float w = lc_clamp(882 / s->orthoHeight, 60, 112);
    unsigned tint = (lc_winners(r) & (1u << i)) ? 0xffda59
                    : i                         ? lc_mix(r->color[i], 0xffffff, .44f)
                                                : 0xffffff;
    lc_center_name(&s->canvas, px - w * .5f, py - 18, w, 15, tint, i);
    if (!i) {
        lc_center(&s->canvas, px - 44, py - 39, 88, 14, 0xffffff, "YOU");
        lc_line(&s->canvas, px - 23, py - 33, px - 19, py - 28, 2, tint, 255);
        lc_line(&s->canvas, px - 19, py - 28, px - 15, py - 33, 2, tint, 255);
    }
}
static void draw(const void *state, const LcRound *r, LcScene *s) {
    const Match *g = state;
    double t = g->tick / 60.;
    s->minimalHud = true;
    s->night = true;
    frame(s, g->n);
    lc_bloom(s, .38f, 1.15f);
    lc_fog(s, (LcVec){.008f, .011f, .023f}, 38, 46, 1);
    lc_sunlight(s, (LcVec){-.38f, -.74f, -.55f}, (LcVec){.455f, .533f, .65f}, (LcVec){.08f, .10f, .16f});
    lc_prop(s, "courtyard", 0, 0, 0, 0, 1, 0xffffff);
    for (int side = -1; side <= 1; side += 2) {
        lc_prop(s, "tower", side * (span(g->n) + 2.75f), 0, 0, 0, 1, 0xffffff);
        for (int k = -6; k <= 2; k += 4) {
            lc_prop(s, "pillar", side * 10.8f, 0, k, 0, 1, 0x9eabbd);
        }
    }
    fire(s, g->n, g->tick, t);
    lc_halo(s, rope_at(t), (LcVec){span(g->n) * 1.5f, .54f, .54f}, 0xff5814, .63f);
    lc_volume(s, (LcVolume){LC_MIST, {0, .1f, 0}, {18, .8f, 12}, 0x5874ad, .055f, .023f});
    int alive = 0;
    for (int i = 0; i < g->n; i++) {
        avatar(s, g, r, i, t);
        alive += g->p[i].out < 0;
    }
    LcCanvas *c = &s->canvas;
    lc_panel(c, 384, 620, 512, 76, 12, 0x0d111c, 232);
    lc_center(c, 384, 632, 512, 19, 0xfff4d6, "%.1fs   ·   %d / %d surviving", t, alive, g->n);
    lc_center(c, 384, 663, 512, 15, 0xbcc6dc,
              g->p->out < 0 ? "SPACE / CLICK TO JUMP   ·   %d cleared%s" : "ELIMINATED   ·   %d cleared%s",
              g->p->cleared, r->practice ? "   ·   R to restart" : "");
}
