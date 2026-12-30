#pragma once
typedef struct {
    LcXZ at;
    float w, d, height;
} Block;
#include "layout.h"
enum { STEPS = 24, ROUND = 5400, FLIP = 33, ROLL = 36, RESPAWN = 600, TRAIL = 14 };
static const float disc_radius = .36f;
typedef struct {
    float t;
    LcVec normal;
} Contact;
static LcVec along(LcVec a, LcVec v, float t) { return lc_vadd(a, lc_vmul(v, t)); }
static LcXZ right_of(float yaw) { return (LcXZ){cosf(yaw), sinf(yaw)}; }
static LcXZ forward(float yaw) { return (LcXZ){sinf(yaw), -cosf(yaw)}; }
static LcVec block_center(Block b) { return lc_xyz(b.at, b.height * .5f); }
// The inner hull is the intersection of eight wall planes and three tapered rings.
static void plane(Contact *best, LcVec p, LcVec travel, LcVec n, float limit, float margin) {
    float speed = lc_vdot(travel, n);
    if (speed >= -1.e-6f) {
        return;
    }
    float gap = lc_vdot(p, n) + limit - margin;
    float t = -gap / speed;
    if (gap >= -.0001f && t < best->t && t <= 1) {
        *best = (Contact){fmaxf(t, 0), n};
    }
}
static Contact cast(LcVec p, LcVec travel, float radius) {
    Contact best = {.t = 2};
    plane(&best, p, travel, (LcVec){0, 1, 0}, 0, radius);
    for (int i = 0; i < 8; i++) {
        LcXZ inward = lc_forward(i * LC_PI / 4);
        plane(&best, p, travel, lc_xyz(inward, 0), 18, radius);
        if (fmaxf(p.y, p.y + travel.y) + radius > 4.5f) {
            static const float slope[] = {2 / 3.5f, 2, 9 / 2.5f},
                               intercept[] = {18 + 5 * 2 / 3.5f, 33, 52.2f};
            for (int k = 0; k < 3; k++) {
                LcVec n = lc_xyz(inward, -slope[k]);
                float len = lc_vlength(n);
                plane(&best, p, travel, lc_vmul(n, 1 / len), intercept[k] / len, radius);
            }
        }
    }
    for (unsigned k = 0; k < STEPS; k++) {
        Block b = blocks[k];
        LcVec n;
        float t = lc_cast_box(lc_vsub(p, block_center(b)), travel,
                              (LcVec){b.w + radius, b.height * .5f + radius, b.d + radius}, &n);
        if (t < best.t) {
            best = (Contact){t, n};
        }
    }
    return best;
}
static bool sight(LcVec a, LcVec b, float margin) {
    LcVec v = lc_vsub(b, a);
    float length = lc_vlength(v);
    return length < .001f || cast(a, lc_vmul(v, fmaxf(0, 1 - disc_radius / length)), margin).t > 1;
}
static bool touches(Block b, LcXZ p, float r) {
    return hypotf(fmaxf(0, fabsf(p.x - b.at.x) - b.w), fmaxf(0, fabsf(p.z - b.at.z) - b.d)) < r;
}
static bool walkable(LcXZ p, float y) {
    if (fmaxf(fabsf(p.x), fabsf(p.z)) > 17.401f || fabsf(p.x) + fabsf(p.z) > 24.98f) {
        return false;
    }
    for (int i = 0; i < STEPS; i++) {
        if (blocks[i].height > y + .025f && touches(blocks[i], p, .34f)) {
            return false;
        }
    }
    return true;
}
static LcXZ move_xz(LcXZ a, LcXZ v, float y) {
    LcXZ p = lc_add(a, v);
    if (walkable(p, y)) {
        return p;
    }
    if (walkable((LcXZ){p.x, a.z}, y)) {
        a.x = p.x;
    }
    if (walkable((LcXZ){a.x, p.z}, y)) {
        a.z = p.z;
    }
    for (int k = 0; k < 4; k++) {
        LcXZ n = lc_forward((k + .5f) * LC_PI / 2);
        float outside = lc_dot(p, n) - 17.65f;
        if (outside > 0) {
            LcXZ q = lc_sub(p, lc_mul(n, outside));
            if (walkable(q, y)) {
                return q;
            }
        }
    }
    return a;
}
static float support(LcXZ p, float y) {
    float top = 0;
    for (int k = 0; k < STEPS; k++) {
        if (blocks[k].height <= y + .025f && touches(blocks[k], p, .315f)) {
            top = fmaxf(top, blocks[k].height);
        }
    }
    return top;
}
static float decay(float speed, float dt) {
    float glide = powf(speed / 36, 1.65f) - dt / 3;
    return glide > 0 ? 36 * powf(glide, 1 / 1.65f) : 0;
}
static LcVec returning(LcVec v, LcVec to, float dt) {
    LcVec dir = lc_vunit(to), old = lc_vunit(v);
    float speed = lc_vlength(v);
    if (speed > .00001f) {
        float c = lc_clamp(lc_vdot(dir, old), -1, 1);
        float a = fminf(16 * dt, acosf(c));
        LcVec side = lc_vsub(dir, lc_vmul(old, c));
        if (c < -.99999f) {
            side = fabsf(old.y) < .9f ? (LcVec){old.z, 0, -old.x} : (LcVec){0, -old.z, old.y};
        }
        v = lc_vmul(lc_vadd(lc_vmul(old, cosf(a)), lc_vmul(lc_vunit(side), sinf(a))), speed);
    }
    v = along(v, dir, 30 * dt);
    float len = lc_vlength(v);
    return len > 22 ? lc_vmul(v, 22 / len) : v;
}
typedef enum { HELD, AIR, REST, SPENT } Phase;
typedef struct {
    Phase stage;
    LcVec p, previous, v, trail[TRAIL];
    float budget;
    int age, delay;
    unsigned credit, ink, history;
    bool hazard, locked, pulling, blocked;
} Disc;
typedef struct {
    LcVec p;
    LcXZ speed;
    float yaw, pitch, vy, charge, battery, baseYaw;
    int roll, rollSign, rollWait, buffered, flip, groundTicks, protect, dead, shield, thrown, flash;
    int halves, kills, blocks, banks, bestCombo, combo;
    bool grounded, flipped, rolled, committed, guard, exhausted, charging;
    Disc disc;
} Runner;
typedef struct {
    Runner runner[LC_PLAYERS];
    struct Flash {
        LcVec p;
        unsigned tick, color;
        bool blast;
    } glow[24];
    int next, finale, last, delta;
    unsigned watch, leaders;
    float bass;
} Arena;
typedef struct {
    LcXZ move;
    float yaw, pitch;
    int roll;
    bool jump, sprint, charge, fire, pull, guard;
} Intent;
static LcVec hand(const Runner *b) { return lc_vadd(b->p, lc_xyz(lc_mul(right_of(b->yaw), .55f), 1)); }
static LcVec middle(const Runner *b) { return lc_vadd(b->p, (LcVec){0, .9f, 0}); }
static LcVec aim(const Runner *b) { return lc_aim(b->yaw, b->pitch); }
static float morph(const Runner *p) {
    return p->guard ? lc_smooth(fminf(FLIP - p->flip, p->flip) / 7.2f) : 0;
}
static LcVec shield_center(const Runner *p) {
    float m = 1 - morph(p);
    return along(lc_vadd(middle(p), (LcVec){0, .15f * m, 0}), aim(p), .78f * m);
}
static void place(Runner *p, unsigned i, LcXZ pos, bool respawn) {
    int score = p->halves, kills = p->kills, blocksHit = p->blocks;
    float face = atan2f(-pos.x, pos.z);
    *p = (Runner){.p = lc_xyz(pos, 0),
                  .grounded = true,
                  .yaw = face,
                  .baseYaw = face,
                  .pitch = -LC_PI / 12,
                  .battery = 1,
                  .protect = respawn ? 120 : 0,
                  .bestCombo = p->bestCombo,
                  .halves = score,
                  .kills = kills,
                  .blocks = blocksHit};
    p->disc = (Disc){.credit = i, .ink = i, .p = hand(p)};
}
static void respawn(Arena *a, unsigned i, const LcRound *r) {
    LcXZ best = {0};
    float gap = -1;
    for (int k = 0; k < 48; k++) {
        LcXZ p = lc_mul(lc_forward(2 * LC_PI * ((float)i / r->count + k / 48.f)), 12.96f);
        if (!walkable(p, 0)) {
            continue;
        }
        float closest = 100;
        for (unsigned j = 0; j < r->count; j++) {
            if (j != i && !a->runner[j].dead) {
                closest = fminf(closest, lc_dist(lc_xz(a->runner[j].p), p));
            }
        }
        if (closest > gap) {
            best = p;
            gap = closest;
        }
    }
    place(a->runner + i, i, best, true);
    if (!i) {
        a->runner[i].baseYaw -= r->aimX;
    }
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Arena *a = data;
    *a = (Arena){0};
    float offset = r->practice ? 0 : lc_rand(r, 4096) * (2 * LC_PI / 4096);
    for (unsigned i = 0; i < r->count; i++) {
        LcXZ p = lc_mul(lc_forward(offset + i * 2 * LC_PI / r->count), 12.96f);
        if (r->practice && i < 3) {
            p = i == 0 ? (LcXZ){0, 1} : i == 1 ? (LcXZ){0, -6} : (LcXZ){0, -10};
        }
        place(a->runner + i, i, p, false);
    }
}
