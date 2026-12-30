#pragma once
// Solve |position + velocity*t| = initialRadius + growth*t.
// Also used for moving targets and for the expanding deflector.
static float intercept(LcXZ d, LcXZ v, float growth, float initial) {
    float a = squared(v) - growth * growth, b = lc_dot(d, v) - initial * growth,
          c = squared(d) - initial * initial;
    if (c <= 0) {
        return 0;
    }
    if (fabsf(a) < .000001f) {
        return b < 0 ? -.5f * c / b : 1.e6f;
    }
    float h = b * b - a * c;
    if (h < 0) {
        return 1.e6f;
    }
    float t = (-b - sqrtf(h)) / a;
    return t >= 0 ? t : 1.e6f;
}
static LcXZ lead(LcXZ d, LcXZ v, float speed, float muzzle) {
    float t = intercept(d, v, speed, muzzle);
    if (t < 1.e5f) {
        d = advance(d, v, t);
    }
    return squared(d) > .000001f ? lc_direction(d) : (LcXZ){0, 1};
}
static void fire(Sector *g, LcRound *r, int i) {
    Pilot *p = g->pilot + i;
    int spread = !!(p->weapon & TRIPLE);
    if (g->t < p->fireAt || g->bolts + 1 + spread * 2 > BOLTS) {
        return;
    }
    bool explosive = p->weapon & EXPLOSIVE;
    p->immune = 0;
    p->fireAt = g->t + (p->rapidEnd > g->t ? 10 : 20) * (explosive ? 2 : 1);
    for (int k = -spread; k <= spread; k++) {
        LcXZ n = lc_rotate(p->aim, -k * LC_PI / 15);
        g->bolt[g->bolts++] = (Bolt){.p = advance(p->p, n, .8f),
                                     .v = lc_mul(n, 60),
                                     .owner = i,
                                     .expires = g->t + 50,
                                     .bounces = p->weapon & RICOCHET ? 2 : 0,
                                     .explosive = explosive};
    }
    hear(g, r, p->p, "shot");
}
static void retaliate(Sector *g, LcRound *r, int team) {
    Base *p = g->base + team;
    int i = p->owner;
    if (p->target < 0) {
        return;
    }
    Pilot *q = g->pilot + p->target;
    LcXZ d = lc_sub(q->p, p->at);
    if (!p->hp || !q->hp || i == p->target || !can_hit(g, i, p->target) || squared(d) > 2500) {
        p->target = -1;
        p->shots = 0;
        return;
    }
    if (g->t < p->defense || g->bolts >= BOLTS) {
        return;
    }
    float muzzle = fminf(2.4f, .5f * lc_length(d));
    LcXZ n = lead(d, q->v, 28.125f, muzzle);
    g->bolt[g->bolts++] = (Bolt){.p = advance(p->at, n, muzzle),
                                 .v = lc_mul(n, 28.125f),
                                 .owner = i,
                                 .expires = g->t + 108, // Turrets spawn after the bolt pass.
                                 .turret = true};
    p->shots = (p->shots + 1) % 3;
    p->defense = g->t + (p->shots ? 6 : 60);
    hear(g, r, p->at, "shot");
}
enum { EMPTY, EDGE, STONE, HULL, BASE, WAVE };
typedef struct {
    float t;
    int kind, idx;
} Hit;
static void candidate(Hit *h, LcXZ p, LcXZ v, LcXZ target, float radius, int kind, int idx) {
    LcXZ d = lc_sub(p, target);
    if (fabsf(d.x) > radius + fabsf(v.x) || fabsf(d.z) > radius + fabsf(v.z)) {
        return;
    }
    float t = lc_cast_sphere(lc_xyz(d, 0), lc_xyz(v, 0), radius);
    if (t < h->t) {
        *h = (Hit){t, kind, idx};
    }
}
static Hit trace(const Sector *g, const Bolt *b, LcXZ v, float remain) {
    Hit h = {2, EMPTY, 0};
    for (int j = 0; j < g->rocks; j++) {
        candidate(&h, b->p, v, g->rock[j].p, radius(g->rock[j]) + .08f, STONE, j);
    }
    for (int i = 0; i < g->n; i++) {
        if (i == b->owner || !can_hit(g, b->owner, i)) {
            continue;
        }
        const Pilot *p = g->pilot + i;
        if (p->hp) {
            candidate(&h, b->p, v, p->p, .63f, HULL, i);
        }
        if (p->waveEnd <= g->t || (b->waves & (1u << i))) {
            continue;
        }
        float start = .5f * (25 - (p->waveEnd - g->t) - remain);
        LcXZ d = lc_sub(b->p, p->wave);
        if (start > .01f && squared(d) <= start * start) {
            continue;
        }
        float t = intercept(d, v, .5f * remain, start);
        if (t <= 1 && t < h.t && lc_dot(v, advance(d, v, t)) < 0) {
            h = (Hit){t, WAVE, i};
        }
    }
    if (!b->turret) {
        for (int j = 0; j < g->sides; j++) {
            if (g->base[j].hp && (j != side(g, b->owner) || g->friendly)) {
                candidate(&h, b->p, v, g->base[j].at, 2.2f, BASE, j);
            }
        }
    }
    if (squared(lc_add(b->p, v)) > g->radius * g->radius) {
        float a = squared(v), b0 = lc_dot(b->p, v), c = squared(b->p) - g->radius * g->radius;
        float t = a > 0 ? lc_clamp((sqrtf(fmaxf(0, b0 * b0 - a * c)) - b0) / a, 0, 1) : 0;
        if (t < h.t) {
            h = (Hit){t, EDGE, 0};
        }
    }
    return h;
}
static bool flight(Sector *g, LcRound *r, Bolt *b) {
    if (g->t >= b->expires) {
        return false;
    }
    float remain = 1;
    for (int redirect = 0; redirect < 7 && remain > .00001f; redirect++) {
        LcXZ v = lc_mul(b->v, r->dt * remain);
        Hit h = trace(g, b, v, remain);
        if (!h.kind) {
            b->p = lc_add(b->p, v);
            return true;
        }
        b->p = advance(b->p, v, h.t);
        remain *= 1 - h.t;
        int j = h.idx, skip = -1;
        LcXZ n = lc_direction(b->p);
        if (h.kind == WAVE) {
            b->owner = j;
            b->turret = false;
            b->waves |= 1u << j;
            n = lc_direction(lc_sub(b->p, g->pilot[j].wave));
            b->p = advance(b->p, n, .02f);
            b->v = lc_mul(n, lc_length(b->v));
            burst(g, b->p, 1, r->color[j]);
            continue;
        }
        if (h.kind == STONE) {
            n = lc_direction(lc_sub(b->p, g->rock[j].p));
            skip = g->rock[j].id;
            strike(g, r, j, b->owner, 1);
        }
        if (h.kind == HULL) {
            hurt(g, r, j, b->owner, 1 + b->explosive);
        }
        if (h.kind == BASE) {
            siege(g, r, j, b->owner, 1 + b->explosive);
        }
        if (b->explosive) {
            blast(g, r, b->p, b->owner, h.kind == HULL ? j : -1, skip, 3.5f);
        }
        if (!b->bounces || (h.kind != STONE && h.kind != EDGE)) {
            return false;
        }
        b->bounces--;
        b->v = lc_reflect(b->v, n);
        b->p = advance(b->p, lc_direction(b->v), .02f);
    }
    return true;
}
static bool in_beam(const Pilot *p, LcXZ at, float rad) {
    LcXZ d = lc_sub(at, p->p);
    float t = lc_clamp(lc_dot(d, p->beam), 2.3f, 49.3f);
    return squared(advance(d, p->beam, -t)) <= (rad + 1.5f) * (rad + 1.5f);
}
static void lasers(Sector *g, LcRound *r, int i) {
    Pilot *p = g->pilot + i;
    if (g->t >= p->beamEnd) {
        return;
    }
    for (int j = 0; j < g->n; j++) {
        if (i == j || !can_hit(g, i, j)) {
            continue;
        }
        Pilot *q = g->pilot + j;
        unsigned bit = 1u << j;
        if (!(p->shipsHit & bit) && q->hp && g->t >= q->immune && in_beam(p, q->p, .55f)) {
            p->shipsHit |= bit;
            hurt(g, r, j, i, 5);
        }
    }
    for (int j = 0; j < g->sides; ++j) {
        const Base *b = &g->base[j];
        unsigned bit = 1u << j;
        if (!(p->basesHit & bit) && b->hp && (side(g, i) != j || g->friendly) && in_beam(p, b->at, 2.2f)) {
            p->basesHit |= bit;
            siege(g, r, j, i, 5);
        }
    }
    for (int j = g->rocks - 1; j >= 0; j--) {
        Rock *b = g->rock + j;
        if (!(b->beams & (1u << i)) && in_beam(p, b->p, radius(*b))) {
            b->beams |= 1u << i;
            strike(g, r, j, i, 5);
        }
    }
}
static void abilities(Sector *g, LcRound *r, int i, Order c) {
    Pilot *p = g->pilot + i;
    if (c.act & BUY && !purchase(g, r, i) && !i) {
        notice(g, 5);
    }
    const Base *home = &g->base[side(g, i)];
    if ((c.act & HOME) && home->hp && g->t >= p->warpAt) {
        burst(g, p->p, 2, r->color[i]);
        p->p = home->at;
        p->v = (LcXZ){0};
        p->beamEnd = 0;
        p->warpAt = g->t + 600;
        if (p->immune < g->t + 30) {
            p->immune = g->t + 30;
        }
        if (p->fireAt < g->t + 30) {
            p->fireAt = g->t + 30;
        }
        burst(g, p->p, 2, r->color[i]);
        hear(g, r, p->p, "warp");
    }
    if ((c.act & PULSE) && g->t >= p->waveAt) {
        p->waveAt = g->t + 300;
        p->waveEnd = g->t + 24;
        p->wave = p->p;
    }
    if (g->t < p->immune) {
        return;
    }
    if ((c.act & BOMB) && p->charges && !p->bombEnd && lc_length(c.cursor) <= g->radius) {
        p->charges--;
        p->bomb = c.cursor;
        p->bombEnd = g->t + 180;
        hear(g, r, c.cursor, "pull");
        for (int k = 0; k < g->bolts; k++) {
            g->bolt[k].bent &= ~(1u << i);
        }
    }
    if ((c.act & BEAM) && p->lasers && g->t >= p->beamAt) {
        p->lasers--;
        p->beam = c.aim;
        p->beamAt = g->t + 120;
        p->beamEnd = g->t + 90;
        p->shipsHit = p->basesHit = 0;
        for (int j = 0; j < g->rocks; j++) {
            g->rock[j].beams &= ~(1u << i);
        }
        hear(g, r, p->p, "beam");
    }
}
