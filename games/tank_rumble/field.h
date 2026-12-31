#pragma once
typedef LcXZ V;
typedef struct {
    float forward, reverse, acceleration, brake, turn, slew, radius, hp, period, damage, speed, range,
        splash, blast, spread, muzzle, distance, height, barrel;
} Spec;
typedef struct {
    V center, half, axis;
    float height;
} Block;
#include "layout.h"
enum { N = 8, SHOTS = 160, MINES = 32, WRECKS = 16, DURATION = 10800 };
enum { EMPTY, REPAIR, TURBO, MINE, MISSILE, SHIELD };
enum { JEEP, STRIKER, RHINO };
enum { FIRST = AIM_LEFT, SECOND = AIM_RIGHT, THIRD = AIM_UP, USE = THROW };
static const float rad = LC_PI / 180, dt = 1.f / 60;

typedef struct {
    V pos;
    int kind, next, hp, shield, held, charges, score, kills, deaths, streak;
    int protect, ready, shieldEnd, turbo, respawn, flash, pain;
    float heading, gun, speed, spin, steer, roll, tilt, rate, accel;
    int decide, reverse, failure, toolAt;
    float steering;
    bool chosen;
} Tank;
typedef struct {
    V pos, delta;
    int owner, gun, target, expires;
    bool missile;
} Shot;
typedef struct {
    V pos;
    int owner, armed, expires;
    bool clear;
} Mine;
typedef struct {
    int kind, refill;
} Pad;
typedef struct {
    V pos;
    int kind, birth;
    float heading;
} Wreck;
typedef struct {
    V pos;
    int time;
    float y;
    LcEffect kind;
    unsigned color;
} Impact;
typedef struct {
    int n, tick, select, hover, shots, mines, wall[WALLS];
    unsigned next, fx;
    Tank p[N];
    Shot shot[SHOTS];
    Mine mine[MINES];
    Pad pad[8];
    Wreck wreck[WRECKS];
    Impact impact[64];
    float yaw, pitch, boom;
    unsigned audible;
    bool practice, playing;
    LcMarks tracks;
    float travel[N];
} Match;
typedef struct {
    float move, steer, aim;
    bool fire, use;
} Input;
static V offset(V p, float heading, float distance) {
    return lc_add(p, lc_mul(lc_forward(heading), distance));
}
static V axes(V v, V dir) { return (V){lc_cross(v, dir), lc_dot(v, dir)}; }
static V world(V v, V dir) { return (V){dir.z * v.x + dir.x * v.z, -dir.x * v.x + dir.z * v.z}; }
static bool solid(const Match *g, int i) { return i < SOLID || g->wall[i - SOLID] > 0; }
static int grid(float x) { return (int)lc_clamp(floorf(x * .125f) + 17, 0, 33); }
static bool resolve(const Match *g, V *pos, float radius) {
    V before = *pos;
    for (int pass = 0; pass < 2; pass++) {
        int cell = 34 * grid(pos->z) + grid(pos->x);
        for (int j = cells[cell]; j < cells[cell + 1]; j++) {
            int id = indexes[j];
            const Block *b = cover + id;
            if (!solid(g, id)) {
                continue;
            }
            V v = axes(lc_sub(*pos, b->center), b->axis);
            if (lc_push_disk(&v, radius, b->half)) {
                *pos = lc_add(b->center, world(v, b->axis));
            }
        }
    }
    *pos = lc_limit(*pos, 130 - radius);
    return lc_dist(*pos, before) > .00001f;
}
// The baked grid includes every block overlapping the cell plus a Rhino's radius.
// Rays visit the bounding rectangle, testing each block at most once.
static float trace(const Match *g, V start, V end, float height, int *wall) {
    V d = lc_sub(end, start);
    float best = lc_disk_exit(start, d, 130);
    if (wall) {
        *wall = -1;
    }
    unsigned seen[(SOLID + WALLS + 31) / 32] = {0};
    int x0 = grid(fminf(start.x, end.x)), x1 = grid(fmaxf(start.x, end.x));
    int z0 = grid(fminf(start.z, end.z)), z1 = grid(fmaxf(start.z, end.z));
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            int cell = z * 34 + x;
            for (int j = cells[cell]; j < cells[cell + 1]; j++) {
                int id = indexes[j];
                unsigned bit = 1u << (id % 32);
                if (seen[id / 32] & bit) {
                    continue;
                }
                seen[id / 32] |= bit;
                const Block *b = cover + id;
                if (!solid(g, id) || b->height < height) {
                    continue;
                }
                V p = axes(lc_sub(start, b->center), b->axis), delta = axes(d, b->axis);
                float enter = 0, leave = best;
                if (lc_clip_slab(p.x, delta.x, b->half.x, &enter, &leave) &&
                    lc_clip_slab(p.z, delta.z, b->half.z, &enter, &leave) && enter < best) {
                    best = enter;
                    if (wall) {
                        *wall = id >= SOLID ? id - SOLID : -1;
                    }
                }
            }
        }
    }
    return best;
}
static void impact(Match *g, V pos, float y, LcEffect kind, unsigned color) {
    g->impact[g->fx++ % 64] = (Impact){pos, g->tick, y, kind, color};
    if (kind == LC_BLAST) {
        lc_mark(&g->tracks, g->tick, LC_SCORCH, lc_xyz(pos, 0), 2.65f, g->tick * .7f);
    }
}
static void cue(LcRound *r, const char *id, V pos) { lc_sound_at(r, id, lc_xyz(pos, 1.4f), 11, 97); }
static void deploy(Match *g, int i, int index) {
    Tank *p = g->p + i;
    *p = (Tank){.pos = spawns[index],
                .kind = p->next,
                .next = p->next,
                .hp = (int)spec[p->next].hp,
                .protect = g->tick + 90,
                .ready = g->tick + 18,
                .score = p->score,
                .kills = p->kills,
                .deaths = p->deaths};
    p->heading = p->gun = lc_bearing(lc_mul(p->pos, -1));
    if (!i) {
        g->yaw = p->heading;
        g->pitch = 12 * rad;
        g->boom = spec[p->kind].distance;
    }
}
static int farthest(const Match *g, LcRound *r, int slot) {
    float best = -1;
    int index = 0, ties = 0;
    for (int i = 0; i < 12; i++) {
        float d = 1.e7f;
        for (int j = 0; j < g->n; j++) {
            if (j != slot && g->p[j].hp) {
                V u = lc_sub(g->p[j].pos, spawns[i]);
                d = fminf(d, lc_dot(u, u));
            }
        }
        if (d > best + .001f) {
            best = d;
            index = i;
            ties = 1;
        } else if (fabsf(d - best) <= .001f && !lc_rand(r, ++ties)) {
            index = i;
        }
    }
    return index;
}
static void drive(Match *g, Tank *p, Input in) {
    const Spec *s = spec + p->kind;
    float k = p->turbo > g->tick ? 1.6f : 1;
    float target = (in.move >= 0 ? s->forward : s->reverse) * k * in.move;
    float rate = !p->speed || (fabsf(target) > fabsf(p->speed) && target * p->speed > 0)
                     ? s->acceleration * k
                     : s->brake;
    p->speed = lc_approach(p->speed, target, rate * dt);
    p->heading = lc_wrap_angle(p->heading + in.steer * s->turn * rad * dt);
    V before = p->pos;
    p->pos = offset(p->pos, p->heading, p->speed * dt);
    bool contact = resolve(g, &p->pos, s->radius);
    float moved = lc_dot(lc_forward(p->heading), lc_sub(p->pos, before));
    if (contact) {
        p->speed = copysignf(fminf(fabsf(p->speed), fabsf(moved) / dt + .5f), p->speed);
    }
    p->gun = lc_turn_toward(p->gun, in.aim, s->slew * rad * dt);
    p->failure = (contact && in.move > 0 && moved < .015f) ? p->failure + 1 : 0;
    float v = p->rate + (moved / dt - p->rate) * (1 - expf(-10 * dt));
    p->accel += ((v - p->rate) / dt - p->accel) * (1 - expf(-6 * dt));
    p->rate = v;
    p->spin = lc_wrap_angle(p->spin + moved / .48845f);
    p->steer += (lc_clamp(in.steer * s->turn * .3f * (v < -.5f ? -1 : 1), -25, 25) * rad - p->steer) *
                (1 - expf(-12 * dt));
    p->tilt += (lc_clamp(-p->accel * .2f, -3.5f, 3.5f) * rad - p->tilt) * (1 - expf(-7 * dt));
    p->roll +=
        (lc_clamp(v * in.steer * s->turn * rad * .27f, -4.5f, 4.5f) * rad - p->roll) * (1 - expf(-7 * dt));
}
static void separate(Match *g) {
    for (int i = 0; i < g->n; i++) {
        Tank *p = g->p + i;
        if (!p->hp) {
            continue;
        }
        for (int j = i + 1; j < g->n; j++) {
            Tank *q = g->p + j;
            if (!q->hp) {
                continue;
            }
            float a = spec[p->kind].radius, b = spec[q->kind].radius, d = lc_dist(p->pos, q->pos);
            if (d >= a + b) {
                continue;
            }
            V n = d < .0001f ? lc_forward(p->heading + LC_PI / 2) : lc_direction(lc_sub(q->pos, p->pos));
            float share = (q->kind + 1.f) / (p->kind + q->kind + 2);
            p->pos = lc_sub(p->pos, lc_mul(n, (a + b - d) * share));
            q->pos = lc_add(q->pos, lc_mul(n, (a + b - d) * (1 - share)));
            resolve(g, &p->pos, a);
            resolve(g, &q->pos, b);
        }
    }
}
