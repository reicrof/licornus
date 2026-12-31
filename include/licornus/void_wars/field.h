#pragma once
static bool clear_spawn(const Sector *g, LcXZ p, float margin) {
    if (lc_length(p) < 10 || lc_length(p) > g->radius - 4) {
        return false;
    }
    for (int i = 0; i < g->n; i++) {
        const Pilot *q = &g->pilot[i];
        if (lc_dist(p, g->base[side(g, i)].at) < 7 || (q->hp && lc_dist(p, q->p) < margin)) {
            return false;
        }
    }
    return true;
}
static bool spawn_rock(Sector *g, LcRound *r, int size, int slot) {
    if (g->rocks >= ROCKS) {
        return false;
    }
    for (int trial = 0; trial < 48; trial++) {
        LcXZ axis = unit(rng(r) * 2 * LC_PI), p = lc_mul(axis, sqrtf(rng(r)) * (g->radius - 4));
        if (!clear_spawn(g, p, 6)) {
            continue;
        }
        int j = 0;
        while (j < g->rocks && lc_dist(p, g->rock[j].p) >= radius(g->rock[j]) + 2.4f) {
            j++;
        }
        if (j < g->rocks) {
            continue;
        }
        LcXZ dir = unit(rng(r) * 2 * LC_PI);
        Rock b = {.p = p, .size = size, .id = ++g->serial, .slot = slot};
        b.v = lc_mul(dir, 1.3f + 2 * rng(r));
        b.angle = rng(r) * 6;
        b.hot = slot < 0 && rng(r) < .12f;
        g->rock[g->rocks++] = b;
        return true;
    }
    return false;
}
static void replenish(Sector *g, LcRound *r) {
    int load = 0, ordinary = 0;
    unsigned slots = 0;
    for (int j = 0; j < g->rocks; j++) {
        Rock b = g->rock[j];
        load += 1 << (b.size - 1);
        if (b.slot >= 0) {
            slots |= 1u << b.slot;
        } else {
            ordinary++;
        }
    }
    if (g->t % 120 == 0 && ordinary < 8 + 4 * g->n && load <= 220) {
        spawn_rock(g, r, 1 + lc_rand(r, 3), -1);
    }
    for (int i = 0; i < g->slots; i++) {
        if (!(slots & (1u << i)) && g->t >= g->nextGold[i] && !spawn_rock(g, r, 3, i)) {
            g->nextGold[i] = g->t + 60;
        }
    }
}
static void drop(Sector *g, LcRound *r, LcXZ p, bool sure) {
    if (g->drops < DROPS && (sure || rng(r) < (g->surge ? .245f : .084f))) {
        g->drop[g->drops++] = (Drop){lc_limit(p, g->radius - 1), lc_rand(r, 5), g->t + 1200};
    }
}
static void strike(Sector *g, LcRound *r, int j, int owner, int hits) {
    Rock b = g->rock[j];
    if (b.hot) {
        if (!b.fuse) {
            g->rock[j].fuse = g->t + 42;
            g->rock[j].owner = owner;
        }
        return;
    }
    if (b.hp) {
        for (int k = 0; k < hits && g->rock[j].hp; k++) {
            scatter(g, b.p, 2, -1);
            g->rock[j].hp--;
        }
        if (g->rock[j].hp) {
            return;
        }
    }
    g->rock[j] = g->rock[--g->rocks];
    burst(g, b.p, radius(b), b.slot >= 0 || b.hp ? GOLD : ICE);
    hear(g, r, b.p, "crack");
    drop(g, r, b.p, b.hp > 0);
    if (b.hp) {
        scatter(g, b.p, 6, -1);
        return;
    }
    if (b.slot >= 0) {
        if (b.size == 1) {
            g->nextGold[b.slot] = g->t + 900;
        }
        scatter(g, b.p, b.size == 3 ? 6 + lc_rand(r, 3) : (b.size == 2 ? 3 : 1) + lc_rand(r, 2), -1);
    }
    if (b.size > 1 && g->rocks <= ROCKS - 2) {
        LcXZ n = unit(rng(r) * 2 * LC_PI);
        for (int k = -1; k <= 1; k += 2) {
            Rock child = b;
            child.id = ++g->serial;
            child.size--;
            child.v = advance(b.v, n, k * 2);
            child.p = advance(b.p, n, k * .7f);
            g->rock[g->rocks++] = child;
        }
    }
}
static void blast(Sector *g, LcRound *r, LcXZ pos, int owner, int direct, int skip, float size) {
    burst(g, pos, size, 0xff6930);
    hear(g, r, pos, "boom");
    for (int i = 0; i < g->n; i++) {
        Pilot *p = g->pilot + i;
        LcXZ d = lc_sub(p->p, pos);
        if (!p->hp || lc_length(d) > size + .55f) {
            continue;
        }
        if (i != direct && i != owner) {
            hurt(g, r, i, owner, 1);
        }
        p->v = lc_limit(advance(p->v, lc_direction(d), 8), 20);
    }
    // Descending traversal keeps fragments out of this blast.
    for (int j = g->rocks - 1; j >= 0; j--) {
        Rock *b = g->rock + j;
        LcXZ d = lc_sub(b->p, pos);
        if (b->id == skip || lc_length(d) > size + radius(*b)) {
            continue;
        }
        b->v = lc_limit(advance(b->v, lc_direction(d), 6), 10);
        strike(g, r, j, owner, 1);
    }
}
static void chaos(Sector *g, LcRound *r) {
    bool start = !g->surge && g->t >= SURGE;
    if (start) {
        g->surge = true;
    }
    if (start || (!g->surge && g->t >= g->rush - 180)) {
        g->rush += 1680;
        g->arrive = g->t + 180;
        g->warnings = (g->n + 3) / 4;
        float angle = 2 * LC_PI * rng(r);
        for (int j = 0; j < g->warnings; j++) {
            g->warning[j] = lc_mul(unit(angle + 2 * LC_PI * j / g->warnings), fmaxf(12, g->ring * .45f));
        }
        lc_sound(r, "alarm");
    }
    if (g->warnings && g->t >= g->arrive) {
        int comets = 0;
        for (int j = 0; j < g->rocks; j++) {
            comets += g->rock[j].hp > 0;
        }
        for (int j = 0; j < g->warnings && g->rocks < ROCKS && comets < 3; j++) {
            for (int k = 0; k < 24; k++) {
                LcXZ p = advance(g->warning[j], unit(k * 2.4f), k * .5f);
                if (!clear_spawn(g, p, 5)) {
                    continue;
                }
                g->rock[g->rocks++] = (Rock){.p = p,
                                             .v = lc_mul(lc_direction((LcXZ){-p.z, p.x}), 4),
                                             .slot = -1,
                                             .id = ++g->serial,
                                             .size = 3,
                                             .hp = 8,
                                             .expires = g->t + 1200};
                comets++;
                break;
            }
        }
        g->warnings = 0;
    }
    // Process one pending fuse at a time because an explosion can split other rocks.
    for (int j = 0; j < g->rocks;) {
        Rock b = g->rock[j];
        if (b.hp && g->t >= b.expires) {
            g->rock[j] = g->rock[--g->rocks];
            continue;
        }
        if (b.fuse && g->t >= b.fuse) {
            g->rock[j] = g->rock[--g->rocks];
            blast(g, r, b.p, b.owner, -1, -1, 8);
            drop(g, r, b.p, false);
            j = 0;
            continue;
        }
        j++;
    }
}
static void reflect_rock(Rock *b, LcXZ center, float limit, bool inside) {
    LcXZ d = lc_sub(b->p, center);
    float dist = lc_length(d);
    if (inside ? dist <= limit : dist >= limit) {
        return;
    }
    LcXZ n = dist > .001f ? lc_direction(d) : (LcXZ){0, 1};
    b->p = advance(center, n, limit);
    if (lc_dot(b->v, n) * (inside ? 1 : -1) > 0) {
        b->v = lc_reflect(b->v, n);
    }
}
static void drift(Sector *g, const LcRound *r) {
    for (int j = 0; j < g->rocks; j++) {
        Rock *b = g->rock + j;
        float rad = radius(*b);
        b->p = advance(b->p, b->v, r->dt);
        b->angle += r->dt * (.12f + .06f * (b->id % 7));
        reflect_rock(b, (LcXZ){0}, g->radius - rad, true);
        for (int i = 0; i < g->sides; i++) {
            if (g->base[i].hp) {
                reflect_rock(b, g->base[i].at, 3.2f + rad, false);
            }
        }
        for (int k = 0; k < 3; k++) {
            reflect_rock(b, docks[k], 3.2f + rad, false);
        }
    }
}
static bool gravity_field(LcXZ d, LcXZ *v, float limit, bool detonate, int id, float dt) {
    float len = lc_length(d);
    if (len > gravity) {
        return false;
    }
    if (detonate) {
        *v = lc_mul(len > .03f ? lc_direction(d) : unit(id * 2.399963f), fminf(26, limit));
    } else if (len >= .05f) {
        *v = lc_limit(advance(*v, lc_direction(d), -46.875f * (1 - .65f * len / gravity) * dt), limit);
    }
    return true;
}
static void fields(Sector *g, LcRound *r) {
    for (int i = 0; i < g->n; i++) {
        Pilot *q = g->pilot + i;
        if (!q->bombEnd) {
            continue;
        }
        LcXZ c = q->bomb;
        bool end = g->t >= q->bombEnd;
        if (q->bombEnd - g->t == 24) {
            hear(g, r, c, "bomb");
        }
        for (int k = 0; k < g->n; k++) {
            Pilot *p = g->pilot + k;
            if (p->hp && gravity_field(lc_sub(p->p, c), &p->v, end ? 20 : 100, end, k, r->dt) && end) {
                hurt(g, r, k, i, 2);
            }
        }
        for (int k = 0; k < g->rocks; k++) {
            Rock *b = g->rock + k;
            gravity_field(lc_sub(b->p, c), &b->v, end ? 26 : 24, end, b->id, r->dt);
        }
        for (int k = 0; k < g->coins; k++) {
            Coin *b = g->coin + k;
            gravity_field(lc_sub(b->p, c), &b->v, 28, end, k, r->dt);
        }
        for (int k = 0; k < g->bolts; k++) {
            Bolt *b = g->bolt + k;
            LcXZ d = lc_sub(b->p, c);
            if (!end && (b->bent & (1u << i))) {
                continue;
            }
            if (lc_length(d) <= gravity && lc_length(d) > .001f) {
                b->v = lc_mul(lc_direction(d), lc_length(b->v) * (end ? 1 : -1));
                b->bent |= 1u << i;
            }
        }
        if (end) {
            q->bombEnd = 0;
            burst(g, c, gravity, VIOLET);
        }
    }
}
