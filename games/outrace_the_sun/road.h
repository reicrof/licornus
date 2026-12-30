#pragma once
#include "spine.h"
enum { FINISH = 4266, DEADLINE = 5400, ORBS = 76, HAZARDS = 40 };
enum { FIELD = 1, JUMP, GHOST, MISSILE, HOOK };
enum { PRIMARY = THROW, SECONDARY = RECALL, HAZARD_SWITCH = ACTION };
enum { CYAN = 0x50ecff, PINK = 0xff2b99, GOLD = 0xffdc48 };
static const unsigned tint[] = {0, 0xb06aff, GOLD, 0xcaffcc, 0xff674a, 0x42ffdb};
static const char *powerName[] = {"", "ENERGY FIELD", "JUMP", "GHOST", "SOLAR MISSILES", "GRAPPLING HOOK"};
typedef struct {
    LcXZ at;
    int kind, ready;
    bool fixed;
} Orb;
typedef struct {
    LcXZ at;
    bool ice, gone;
    unsigned contact;
} Danger;
typedef struct {
    LcVec origin, dir, end;
    int age, latched, other, attempts, expiry, serial;
    float sweep, from;
    bool flying;
} Cable;
typedef struct {
    LcVec origin;
    LcXZ target[3];
    int land;
} Volley;
typedef struct {
    LcVec p, previous;
    float speed, lateral, shove, yaw, spin, jumpStart, iceGain, plus, minus;
    int end[6], air, chain, wall, wallCue, flip, ice, slow, fast, immune, tries, armed, rearm, rank;
    int collected, hits, latches, bounces, bashes, saves, checkpoint, horn, flare;
    unsigned color;
    double finish, airtime;
    Cable cable;
    Volley shot;
} Car;
typedef struct {
    Car car[LC_PLAYERS];
    Orb orb[ORBS];
    Danger hazard[HAZARDS];
    int bump[LC_PLAYERS][LC_PLAYERS], bash[LC_PLAYERS][LC_PLAYERS];
    int t, n, orbs, hazards, aiming, button;
    bool clean, aimOK;
    LcXZ target;
    LcVec aim, eye, look, velocity;
    float offset, fov;
} Race;
static float width(float z) { return 20 - 12 * lc_smooth(z / FINISH); }
static float heading(float z) {
    float u = lc_clamp(z / (FINISH * .8f), 0, 1) * LC_PI, a = sinf(u);
    return 14 * LC_PI / 180 * sinf(6 * u) * a * a;
}
static LcVec road(float x, float y, float z) {
    int count = (int)(sizeof spine / sizeof *spine) - 1;
    float k = lc_clamp(z / FINISH, 0, 1) * count;
    int i = (int)k;
    if (i == count) {
        i--;
    }
    LcXZ mid = lc_add(spine[i], lc_mul(lc_sub(spine[i + 1], spine[i]), k - i));
    float a = heading(z);
    return (LcVec){mid.x + x * cosf(a), y, mid.z + x * sinf(a) - fminf(z, 0) - fmaxf(z - FINISH, 0)};
}
static LcVec world(LcVec p) { return road(p.x, p.y, p.z); }
static LcVec forward(float z) {
    float a = heading(z);
    return (LcVec){sinf(a), 0, -cosf(a)};
}
static float toward(float current, float target, float change) {
    return current + lc_clamp(target - current, -change, change);
}
static float lateral(float z, float lane, bool ice) {
    float w = width(z), half = ice ? 2.5f : 1.05f;
    return copysignf(lc_clamp(w * fabsf(lane), half + 1.5f, w - half - .4f), lane);
}
static bool separate(LcXZ a, LcXZ b, float depth, float margin) {
    return fabsf(a.x - b.x) >= margin || fabsf(a.z - b.z) >= depth;
}
static bool clear_lane(const Race *g, LcXZ p, bool ice) {
    for (int i = 0; i < g->orbs; i++) {
        if (!separate(g->orb[i].at, p, 25, (ice ? 2.5f : 1.05f) + 3.05f)) {
            return false;
        }
    }
    return true;
}
static float jitter(int k) { return (k + 1) / 2 * 5 * (k % 2 ? 1 : -1); }
static void obstacles(Race *g) {
    int extra = 0;
    for (int i = 0; 220 + 190 * i < FINISH - 100; i++) {
        float lane = (float[]){-.6f, -.3f, .6f, .3f}[i % 4];
        bool ice = i % 2;
        for (int a = 0; a < 2; a++) {
            float z = 220 + 190 * i + 40 * a;
            LcXZ p = {lateral(z, lane, ice), z};
            if (z >= FINISH - 100 || !clear_lane(g, p, ice)) {
                continue;
            }
            g->hazard[g->hazards++] = (Danger){.at = p, .ice = ice};
            extra += !ice;
            break;
        }
    }
    for (int k = 0; k < extra + 8 && g->hazards < HAZARDS; k++) {
        bool ice = k >= extra;
        int i = ice ? k - extra : k;
        float z = ice ? FINISH * .7f + (FINISH * .3f - 65) * (i + .5f) / 8
                      : FINISH * .68f + (FINISH * .32f - 45) * powf((float)i / (extra - 1), .7f);
        float lane = (i % 2 ? 1 : -1) * (ice ? .5f : i % 4 < 2 ? .38f : .65f);
        for (int a = 0; a <= (ice ? 80 : 64); a++) {
            float x = z + jitter(a);
            if (x < FINISH * 2.f / 3 || x > FINISH - (ice ? 45 : 40)) {
                continue;
            }
            LcXZ p = {lateral(x, lane, ice), x};
            if (!clear_lane(g, p, ice)) {
                continue;
            }
            bool ok = true;
            for (int j = 0; j < g->hazards; j++) {
                if (fabsf(p.z - g->hazard[j].at.z) < 25) {
                    ok = false;
                }
            }
            if (ok) {
                g->hazard[g->hazards++] = (Danger){.at = p, .ice = ice};
                break;
            }
        }
    }
    for (int i = 1; i < g->hazards; i++) {
        Danger d = g->hazard[i];
        int j = i;
        while (j && g->hazard[j - 1].at.z > d.at.z) {
            g->hazard[j] = g->hazard[j - 1];
            j--;
        }
        g->hazard[j] = d;
    }
}
static void populate(Race *g) {
    for (int row = 0; 110 + row * 300 < FINISH - 120; row++) {
        for (int k = 0; k < 5 && g->orbs < ORBS - 8; k++) {
            float z = 110 + row * 300 + 10 * (k % 2);
            g->orb[g->orbs++] = (Orb){.at = {(width(z) - 3) * (.5f * k - 1), z}, .kind = 1 + (row + k) % 5};
        }
    }
    obstacles(g);
    for (int i = 0; i < 8; i++) {
        for (int k = 0; k <= 120; k++) {
            float z = FINISH * .7f + (FINISH * .3f - 150) * (i + .5f) / 8 + jitter(k);
            if (z < FINISH * 2.f / 3 || z > FINISH - 110) {
                continue;
            }
            LcXZ p = {(i % 2 ? 1 : -1) * (width(z) - 3), z};
            bool ok = true;
            for (int j = 0; j < g->hazards; j++) {
                if (!separate(g->hazard[j].at, p, 25, (g->hazard[j].ice ? 2.5f : 1.05f) + 3.05f)) {
                    ok = false;
                }
            }
            for (int j = 0; j < g->orbs; j++) {
                if (!separate(g->orb[j].at, p, 20, 3.9f)) {
                    ok = false;
                }
            }
            if (ok) {
                g->orb[g->orbs++] = (Orb){.at = p, .kind = MISSILE, .fixed = true};
                break;
            }
        }
    }
}
static void chase(Race *g, bool snap) {
    Car *p = g->car;
    float z = p->p.z, y = p->p.y, b = (width(z) - 8) / 12;
    float dt = 1.f / 60, ease = snap ? 1 : 1 - expf(-5 * dt);
    g->offset += (p->p.x * (1 - .88f * b) - g->offset) * ease;
    LcVec eye = lc_vsub(road(g->offset, 5.2f + 3.8f * b + y * .33f, z), lc_vmul(forward(z), 12 + 10 * b));
    LcVec target = road(.6f * g->offset, 1.8f + y * .25f, z + 22);
    g->fov += ((64 + 5 * fminf(1, p->speed / 60)) * LC_PI / 180 - g->fov) * ease;
    if (snap) {
        g->eye = eye;
        g->look = target;
        g->velocity = (LcVec){0};
        return;
    }
    LcVec travel = lc_vsub(road(0, 0, z), road(0, 0, p->previous.z));
    LcVec d = lc_vsub(lc_vadd(g->eye, travel), eye);
    float w = 2 / .13f, k = expf(-dt * w);
    LcVec delta = lc_vmul(lc_vadd(g->velocity, lc_vmul(d, w)), dt);
    g->velocity = lc_vmul(lc_vsub(g->velocity, lc_vmul(delta, w)), k);
    g->eye = lc_vadd(eye, lc_vmul(lc_vadd(d, delta), k));
    g->look = lc_vadd(target, lc_vmul(lc_vsub(lc_vadd(g->look, travel), target), expf(-7 * dt)));
}
static void event(Race *g, LcRound *r, int i, const char *sound, unsigned color) {
    Car *p = g->car + i;
    p->flare = g->t + 18;
    p->color = color;
    if (!i || (fabsf(p->p.z - g->car[0].p.z) < 20 && !r->sound[0])) {
        lc_sound(r, sound);
    }
}
