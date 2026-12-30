#pragma once
// The capsule and the court share dimensions with the original toy arena.
// All coordinates are right-handed world metres with forward at -Z.
enum { BLASTER, DOUBLE, GRENADE };
enum { END = 3600, SPECIALS = 1 + (END - 600) / 480, DARTS = 20 + LC_PLAYERS + SPECIALS * 24 };
static const float eyeHeight = 1.55f, foam = .055f;
static const LcXZ cover[] = {{-6, -6}, {6, -6}, {-6, 6}, {6, 6}};
typedef struct {
    LcCharacter body;
    LcXZ spawn, previous, velocity;
    float yaw, pitch, initial, targetError;
    int score, order, reload, swap, weapon, tagged, marked, recoil, think, next;
    bool loaded;
    double last;
} Player;
typedef struct {
    LcVec at, v;
    int owner, attack, ready;
    unsigned id;
    bool flying;
} Dart;
typedef struct {
    LcVec at, v;
    int owner, fuse;
    unsigned victims;
} Attack;
typedef struct {
    LcXZ at;
    int weapon, expires;
} Pickup;
typedef struct {
    Player player[LC_PLAYERS];
    Dart darts[DARTS];
    Pickup pickup[2];
    Attack attack[SPECIALS];
    int tick, count, n, used, given, next, stock, added;
    unsigned id;
} Match;

static LcXZ position(const Player *p) { return (LcXZ){p->body.x, -p->body.distance}; }
static LcVec eye(const Player *p) { return lc_xyz(position(p), eyeHeight); }
static float unit(LcRound *r) { return lc_rand(r, 1u << 24) / (float)(1u << 24); }
static LcXZ random_point(LcRound *r, float half) {
    float x = unit(r) * 2 - 1;
    return (LcXZ){x * half, (unit(r) * 2 - 1) * half};
}

static bool clear(LcXZ p, float margin) {
    if (fabsf(p.x) > 16 - margin || fabsf(p.z) > 16 - margin) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        LcXZ d = lc_sub(p, cover[i]);
        if (fabsf(d.x) < 1.5f + margin && fabsf(d.z) < 2 + margin) {
            return false;
        }
    }
    return true;
}
static LcXZ recover(LcXZ p, float limit, float margin) {
    p.x = lc_clamp(p.x, -limit, limit);
    p.z = lc_clamp(p.z, -limit, limit);
    for (int i = 0; i < 4; i++) {
        LcXZ d = lc_sub(p, cover[i]);
        float w = 1.5f + margin, h = 2 + margin;
        float x = w - fabsf(d.x), z = h - fabsf(d.z);
        if (x <= 0 || z <= 0) {
            continue;
        }
        if (x <= z) {
            p.x = cover[i].x + (d.x > 0 ? w : -w);
        } else {
            p.z = cover[i].z + (d.z > 0 ? h : -h);
        }
    }
    return p;
}
static float axis(float a, float b, float cross, bool z) {
    b = lc_clamp(b, -15.65f, 15.65f);
    for (int j = 0; j < 4; j++) {
        float at = z ? cover[j].z : cover[j].x, other = z ? cover[j].x : cover[j].z;
        float w = z ? 2.351f : 1.851f, h = z ? 1.851f : 2.351f;
        if (cross <= other - h || cross >= other + h) {
            continue;
        }
        if (a <= at - w) {
            b = fminf(b, at - w);
        }
        if (a >= at + w) {
            b = fmaxf(b, at + w);
        }
    }
    return b;
}
static LcXZ slide(LcXZ from, LcXZ to) {
    from = recover(from, 15.65f, .351f);
    float x = axis(from.x, to.x, from.z, false);
    return (LcXZ){x, axis(from.z, to.z, x, true)};
}
static LcXZ safe_ground(Match *g, LcRound *r) {
    for (int k = 0; k < 1000; k++) {
        LcXZ p = random_point(r, 14.5f);
        if (!clear(p, .65f)) {
            continue;
        }
        bool free = true;
        for (int i = 0; i < g->n; i++) {
            if (lc_dist(position(g->player + i), p) < 1.5f) {
                free = false;
            }
        }
        if (free) {
            return p;
        }
    }
    return (LcXZ){0};
}
static LcXZ scatter(LcRound *r, LcXZ center, bool solid) {
    center = recover(center, 15.449f, .551f);
    for (int j = 0; j < 16; j++) {
        LcXZ d = lc_forward(unit(r) * 2 * LC_PI);
        LcXZ p = lc_add(center, lc_mul(d, sqrtf(solid ? 9 + 27 * unit(r) : .5625f * unit(r))));
        if (clear(p, .55f)) {
            return p;
        }
    }
    if (solid) {
        for (int j = 0; j < 192; j++) {
            LcXZ p = lc_add(center, lc_mul(lc_forward(j * LC_PI / 32), 3 + 1.5f * (j / 64)));
            if (clear(p, .55f)) {
                return p;
            }
        }
    }
    return center;
}

enum { NONE, FLOOR, WALL, COVER };
typedef struct {
    float time;
    LcVec normal;
    int kind;
} Contact;
static Contact solid_hit(LcVec at, LcVec travel, float rad) {
    Contact hit = {.time = 2};
    for (int j = 0; j < 4; j++) {
        LcVec d = lc_vsub(at, lc_xyz(cover[j], 1.2f)), n = {0};
        LcVec h = {1.5f + rad, 1.2f + rad, 2 + rad};
        float t = lc_cast_box(d, travel, h, &n);
        if (t <= 1 && t <= hit.time) {
            hit = (Contact){t, n, COVER};
        }
    }
    float wall = 16 - rad;
    float gap[] = {at.y - rad, wall - at.x, wall + at.x, wall - at.z, wall + at.z};
    const LcVec normals[] = {{0, 1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}};
    for (int i = 0; i < 5; i++) {
        float closing = -lc_vdot(normals[i], travel);
        if (gap[i] >= 0 && closing <= gap[i]) {
            continue;
        }
        float t = gap[i] < 0 ? 0 : gap[i] / closing;
        if (t <= hit.time) {
            hit = (Contact){t, normals[i], i ? WALL : FLOOR};
        }
    }
    return hit;
}
