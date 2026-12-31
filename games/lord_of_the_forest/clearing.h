#pragma once
enum { TREES = 4, COVER = 8, SEEDS = 8, FLIGHT = 180, RECHARGE = 150, MEAL = 45, COOLDOWN = 45 };
typedef struct {
    LcXZ center;
    float radius, height;
} Cover;
typedef struct {
    LcXZ at;
    unsigned tree;
    bool present;
} Seed;
typedef struct {
    LcXZ at, facing, target, push, impact;
    float y, walk;
    int hp, damage, attempts, kills, meals, interrupts, shoves, best;
    int flight, charge, cool, knock, flash, peck, shock, meal, death, call;
    unsigned species, food;
    bool descending, latched, slam;
} Bird;
typedef struct {
    LcXZ move, look, goal;
    bool fly, click, dive;
    int seed;
} Command;
typedef struct {
    Bird bird[LC_PLAYERS];
    Cover obstacle[COVER];
    Seed seed[SEEDS];
    unsigned cap, watch, refill, hold;
    int last, messageTicks;
    char message[48];
    float half, pitch, boom;
} Forest;
static const char *const calls[] = {"robin", "jay", "cardinal", "chickadee", "crow", "finch", "sparrow"};
static LcXZ within(const Forest *g, LcXZ p) {
    float e = g->half - .28f;
    return (LcXZ){lc_clamp(p.x, -e, e), lc_clamp(p.z, -e, e)};
}
// Clip the segment to the vertical interval of each trunk/rock before its planar sweep.
static bool blocked(Cover o, LcXZ a, float y, LcXZ b, float h, float radius, float top) {
    float ceiling = o.height + top;
    if (fminf(y, h) > ceiling) {
        return false;
    }
    LcXZ delta = lc_sub(b, a);
    float lo = y > ceiling ? (y - ceiling) / (y - h) : 0;
    float hi = h > ceiling ? (ceiling - y) / (h - y) : 1;
    return lc_sweep(lc_add(lc_sub(a, o.center), lc_mul(delta, lo)), lc_mul(delta, hi - lo), NULL) <
           o.radius + radius;
}
static bool clear(const Forest *g, LcXZ a, float y, LcXZ b, float h, float radius, float top) {
    for (int i = 0; i < COVER; i++) {
        if (blocked(g->obstacle[i], a, y, b, h, radius, top)) {
            return false;
        }
    }
    return true;
}
static bool open_at(const Forest *g, LcXZ p, float y, float radius) {
    if (fmaxf(fabsf(p.x), fabsf(p.z)) > g->half - radius + .00001f) {
        return false;
    }
    for (int i = 0; i < COVER; i++) {
        Cover o = g->obstacle[i];
        if (y <= o.height + .001f && lc_dist(o.center, p) < o.radius + radius) {
            return false;
        }
    }
    return true;
}
static LcXZ landing(const Forest *g, LcXZ p) {
    for (int i = 0; i < COVER; i++) {
        Cover o = g->obstacle[i];
        LcXZ d = lc_sub(p, o.center);
        float len = lc_length(d);
        if (len < o.radius + .28f) {
            p = within(g, lc_add(o.center,
                                 lc_mul(len < .001f ? (LcXZ){0, 1} : lc_direction(d), o.radius + .282f)));
        }
    }
    return p;
}
static void slide(const Forest *g, Bird *b, LcXZ v) {
    int n = 1 + (int)(lc_length(v) / .126f);
    v = lc_mul(v, 1.f / n);
    while (n--) {
        LcXZ p = within(g, lc_add(b->at, v));
        if (open_at(g, p, b->y, .28f)) {
            b->at = p;
        } else {
            if (open_at(g, (LcXZ){p.x, b->at.z}, b->y, .28f)) {
                b->at.x = p.x;
            }
            if (open_at(g, (LcXZ){b->at.x, p.z}, b->y, .28f)) {
                b->at.z = p.z;
            }
        }
    }
}
static void replenish(Forest *g, LcRound *r) {
    unsigned at = 0, counts[TREES] = {0};
    for (unsigned i = 0; i < g->cap; i++) {
        Seed s = g->seed[i];
        if (s.present) {
            counts[s.tree]++;
        }
    }
    while (at < g->cap && g->seed[at].present) {
        at++;
    }
    if (at == g->cap) {
        return;
    }
    unsigned first = lc_rand(r, TREES);
    for (unsigned n = 0; n < 3; n++) {
        for (unsigned i = 0; i < TREES; i++) {
            unsigned t = (first + i) % TREES;
            if (counts[t] != n) {
                continue;
            }
            for (int attempt = 0; attempt < 32; attempt++) {
                float rad = sqrtf(1 + lc_rand(r, 10000) * .00032025f);
                LcXZ p = lc_add(g->obstacle[t].center,
                                lc_mul(lc_forward(lc_rand(r, 65536) * (2 * LC_PI / 65536)), rad));
                if (!open_at(g, p, 0, .32f)) {
                    continue;
                }
                bool free = true;
                for (unsigned j = 0; j < g->cap; j++) {
                    if (g->seed[j].present && lc_dist(p, g->seed[j].at) < .45f) {
                        free = false;
                    }
                }
                if (free) {
                    g->seed[at] = (Seed){p, t, true};
                    return;
                }
            }
        }
    }
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Forest *g = data;
    float h = 7 + 4 * ((int)r->count - 2) / 18.f;
    *g = (Forest){.half = h,
                  .pitch = atan2f(3, 4.5f),
                  .boom = hypotf(3, 4.5f),
                  .cap = (unsigned)fmaxf(4, ceilf(r->count * .4f)),
                  .last = -1};
    for (int i = 0; i < 4; i++) {
        g->obstacle[i] = (Cover){{(i % 2 ? 1 : -1) * h * .38f, (i < 2 ? -1 : 1) * h * .35f}, .46f, 4.5f};
    }
    g->obstacle[4] = (Cover){{0, -.28f * h}, .7f, .85f};
    g->obstacle[5] = (Cover){{0, .28f * h}, .85f, 1.15f};
    g->obstacle[6] = (Cover){{-.63f * h, 0}, .8f, 1};
    g->obstacle[7] = (Cover){{.63f * h, 0}, .7f, 1.15f};
    for (unsigned i = 0; i < g->cap; i++) {
        replenish(g, r);
    }
    unsigned type = lc_rand(r, 7);
    for (unsigned i = 0; i < r->count; i++) {
        LcXZ d = lc_forward(2 * LC_PI * i / r->count);
        g->bird[i] = (Bird){.at = landing(g, lc_mul(d, h - 1.15f)),
                            .facing = lc_mul(d, -1),
                            .hp = 5,
                            .species = (i + type) % 7,
                            .call = 120 + (int)lc_rand(r, 480)};
    }
    if (r->practice) {
        g->bird[0].at = (LcXZ){0, 1};
        if (r->count > 1) {
            g->bird[1].at = (LcXZ){-.86f, 0};
        }
        if (r->count > 2) {
            g->bird[2].at = (LcXZ){.86f, 0};
        }
    }
}
static bool can_dive(const Forest *g, const Bird *b, LcXZ p) {
    return !b->cool && !b->knock && b->flight && b->y >= .25f && open_at(g, p, 0, .28f) &&
           clear(g, b->at, b->y, p, 0, .28f, .001f);
}
static LcXZ ground_target(const Forest *g, const Bird *b) {
    return within(g, lc_add(b->at, lc_mul(b->facing, fminf(8, (b->y + .45f) / tanf(g->pitch)))));
}
static void land(const Forest *g, Bird *b) {
    b->at = landing(g, b->at);
    b->y = 0;
    b->slam = false;
    b->flight = 0;
    b->charge = RECHARGE;
}
static bool move(const Forest *g, Bird *b, Command c, LcRound *r, unsigned i) {
    if (!b->slam && lc_length(c.look) > .01f) {
        b->facing = lc_direction(c.look);
    }
    if (!c.fly) {
        b->latched = false;
    }
    if (b->cool) {
        b->cool--;
    }
    if (c.dive && !b->slam) {
        LcXZ p = within(g, lc_add(b->at, lc_limit(lc_sub(c.goal, b->at), 8)));
        if (can_dive(g, b, p)) {
            b->slam = true;
            b->target = p;
            b->cool = COOLDOWN;
        }
    }
    if (b->slam) {
        float len = hypotf(b->y, lc_dist(b->target, b->at)), travel = 16 * r->dt;
        if (len <= travel + .00001f) {
            b->at = b->impact = b->target;
            land(g, b);
            b->shock = 24;
            return true;
        }
        b->at = lc_add(b->at, lc_mul(lc_sub(b->target, b->at), travel / len));
        b->y *= 1 - travel / len;
        return false;
    }
    if (!b->flight && b->charge) {
        b->charge--;
    }
    if (!b->knock && !b->charge && !b->flight && c.fly && !b->latched) {
        b->latched = true;
        b->descending = false;
        b->flight = FLIGHT;
        if (!i) {
            lc_sound(r, "flight");
        }
    }
    if (b->knock) {
        slide(g, b, lc_mul(b->push, r->dt));
        b->knock--;
    } else {
        slide(g, b, lc_mul(c.move, (b->flight ? 5.2f : 4.2f) * r->dt));
    }
    if (b->flight) {
        b->flight--;
        b->descending |= !c.fly || b->flight * r->dt <= b->y / 6 + r->dt;
        b->y = b->descending ? fmaxf(0, b->y - 6 * r->dt) : fminf(1.8f, b->y + 5 * r->dt);
        if (!open_at(g, b->at, b->y, .28f)) {
            b->at = landing(g, b->at);
        }
        if (!b->flight || b->y <= 0) {
            land(g, b);
        }
    }
    b->walk = !b->flight && lc_length(c.move) > 0 ? fmodf(b->walk + r->dt / .32f, 1) : 0;
    return false;
}
