#pragma once
// All distances are metres. Positive Z is heading zero. Positions are integrated
// on the host's fixed tick. Human and bot inputs share the same simulation.
#define RAMPS 4
#define SEGMENTS 1536
typedef LcXZ V;
static V ramp(int i) { return lc_mul(lc_forward(i * LC_PI / 2), 40); }
static float ramp_angle(int i) { return (i + 1) * LC_PI / 2; }
typedef struct {
    V a, b;
    float y, birth;
} Wall;
typedef struct {
    bool active;
    V pos, v;
    float height, vy, age;
    int ignore;
    float budget;
    unsigned credit;
    bool blocked, pulling;
} Disc;
typedef struct {
    V pos, lastPos;
    float lastY, heading, height, speed, vertical, energy, boostDelay, aim, pitch, charge, battery;
    float hitFlash, lastHit, thrown, rideEnd, respawn, raise, slide;
    bool release, wasRecall;
    int hp, ram;
    bool guard, empty, recall;
    Disc disc;
    int head, tail;
    V drift;
    unsigned contacts, scrapes, kills, blocks, engine, motorTick;
    float lean, slope, spark;
    bool boost, lifting, flying;
    Wall wall[SEGMENTS];
} Rider;
typedef struct {
    Rider riders[LC_PLAYERS];
    unsigned watch;
    float blast;
    V center;
    float blastY, orbit, pitch, transition;
    LcVec oldEye, oldForward;
} Arena;
typedef LcInput Input;
static void hit(Rider *p, LcRound *r, unsigned id, int points) {
    if (p->hp >= 3 || (points == 1 && p->hp > 0 && r->time - p->lastHit < .1f)) {
        return;
    }
    p->lastHit = r->time;
    p->hitFlash = .24f;
    p->hp += points;
    if (!id || p->hp >= 3) {
        lc_sound(r, p->hp >= 3 ? "crash" : "impact");
    }
    if (p->hp >= 3) {
        p->hp = 3;
        p->disc.active = false;
        p->guard = false;
        p->rideEnd = r->time;
        lc_highlight(r, id, "Bike wreck", 55);
    }
}
static bool crossed(V x, V to, float y, const Wall *w) {
    if (y > w->y + 1.35f || y < w->y - .8f) {
        return false;
    }
    V d = lc_sub(to, x), e = lc_sub(w->b, w->a), u = lc_sub(w->a, x);
    float det = lc_cross(d, e);
    if (fabsf(det) < 1e-6f) {
        return false;
    }
    float t = lc_cross(u, e) / det, z = lc_cross(u, d) / det;
    return t > 0 && t <= 1 && z >= 0 && z <= 1;
}
static Wall *wallhit(Arena *a, LcRound *r, int owner, V x, V to, float y) {
    for (unsigned k = 0; k < r->count; k++) {
        Rider *p = a->riders + k;
        for (int j = p->head - 1; j >= p->tail; j--) {
            Wall *w = p->wall + j % SEGMENTS;
            if ((int)k == owner && r->time - w->birth < .39f) {
                continue;
            }
            if (crossed(x, to, y, w)) {
                return w;
            }
        }
    }
    return NULL;
}
static Input bot(Arena *a, LcRound *r, unsigned id) {
    Rider *p = &a->riders[id];
    float angle = p->heading;
    V f = lc_forward(angle), pred = lc_add(p->pos, lc_mul(f, 11));
    float gap = 300;
    V target = {0};
    for (unsigned j = 0; j < r->count; j++) {
        if (j != id && a->riders[j].hp < 3) {
            float d = lc_dist(a->riders[j].pos, p->pos);
            if (d < gap) {
                gap = d;
                target = a->riders[j].pos;
            }
        }
    }
    float want = lc_bearing(lc_sub(target, p->pos)) - angle;
    float delta = atan2f(sinf(want), cosf(want));
    unsigned buttons = 0, pressed = 0;
    bool danger = lc_length(pred) > 88 || wallhit(a, r, id, p->pos, pred, p->height);
    if (gap > 20 && gap < 72 && fabsf(delta) < .25f && r->time < 3) {
        buttons |= (id % 3 == 1 ? LEFT : RIGHT);
    } else if (danger) {
        buttons |= lc_cross(f, p->pos) > 0 ? LEFT : RIGHT;
        if (p->energy > .3f && p->height < .15f) {
            pressed = ACTION;
        }
    } else if (fabsf(delta) > .23f) {
        buttons |= delta > 0 ? LEFT : RIGHT;
    }
    if (gap > 50 && p->energy > .6f) {
        buttons |= BOOST;
    }
    if (!p->disc.active && gap < 64 && fabsf(delta) < 1.2f && p->charge < .3f) {
        buttons |= THROW;
    }
    if (p->disc.active && p->disc.age > 1.1f) {
        buttons |= RECALL;
    }
    for (unsigned j = 0; j < r->count; j++) {
        if (j != id && a->riders[j].disc.active && lc_dist(a->riders[j].disc.pos, p->pos) < 10) {
            buttons |= GUARD;
        }
    }
    return (Input){.held = buttons, .pressed = pressed, .yaw = lc_clamp(p->aim - delta, -.04f, .04f)};
}
// Steering is measured about +Z. An increasing angle turns the bike left
// in Licornus, where the camera's zero heading looks down -Z.
static float wrap(float a) { return atan2f(sinf(a), cosf(a)); }
static V flank(V v) { return (V){-v.z, v.x}; }
static V axle(const Rider *p) { return lc_mul(lc_forward(p->heading), .825f * cosf(p->slope)); }
static float ground(V at) {
    for (int i = 0; i < RAMPS; i++) {
        V u = lc_forward(ramp_angle(i)), d = lc_sub(at, ramp(i));
        float z = lc_dot(d, u);
        if (z >= 0 && z <= 7 && fabsf(lc_cross(d, u)) <= 2.4f) {
            return .48f * z;
        }
    }
    return 0;
}
static void drive(Rider *p, unsigned id, LcRound *r, Input in) {
    float dt = r->dt;
    p->hitFlash -= dt;
    p->thrown -= dt;
    p->boostDelay -= dt;
    p->spark -= dt;
    float cruise = 24 + fmaxf(0, r->time - 90) * .8f;
    bool boosting = (in.held & (BOOST | SPRINT)) && p->energy >= dt * .2f;
    if (boosting) {
        p->energy -= dt * .2f;
        p->boostDelay = dt;
    }
    p->speed = cruise * (boosting ? 1.3f : 1);
    p->boost = boosting;
    bool fire = in.pressed & ACTION;
    if (!(in.held & ACTION)) {
        p->lifting = false;
    }
    if (fire && p->energy > 0) {
        p->lifting = true;
    }
    if (p->lifting && p->energy > 0) {
        float limit = cruise * .48f + 9;
        limit = sqrtf(fmaxf(0, limit * limit + 38 * (3.36f - p->height)));
        bool tap = fire && p->energy >= .25f;
        float cost = tap ? .25f : fminf(p->energy, dt);
        p->vertical += lc_clamp(limit - p->vertical, 0, tap ? 9 : 40 * cost);
        p->energy -= cost;
        p->boostDelay = 2 * dt;
        p->flying = true;
        p->lifting = p->energy > .00001f;
        if (!id && fire) {
            lc_sound(r, "lift");
            p->motorTick = r->tick + 24;
        }
        if (!id && r->tick >= p->motorTick) {
            lc_sound(r, "throttle");
            p->motorTick = r->tick + 56;
        }
    }
    if (p->boostDelay <= 0) {
        p->energy = fminf(1, p->energy + dt * .2f);
    }
    if (!id && !p->engine) {
        lc_sound(r, "start");
        p->engine = r->tick + 60;
    }
    if (!id && r->tick >= p->engine) {
        lc_sound(r, "motor");
        p->engine = r->tick + 137;
    }
}
static void slide(Rider *p, V normal, float dt, V *to, float reach) {
    V tangent = lc_mul(flank(normal), p->slide);
    V radial = lc_direction(lc_add(p->pos, lc_mul(tangent, dt * p->speed)));
    tangent = lc_mul(flank(radial), p->slide);
    float turn = wrap(lc_bearing(tangent) - p->heading);
    p->heading += lc_clamp(turn, -9.0757f * dt, 9.0757f * dt);
    V wheel = axle(p);
    float proj = fabsf(lc_dot(radial, wheel));
    *to = lc_mul(radial, sqrtf(reach * reach - lc_dot(wheel, wheel) + proj * proj) - proj - .001f);
    if (fabsf(turn) < 9.0757f * dt) {
        p->slide = 0;
    }
}
static void ride(Rider *p, unsigned id, LcRound *r, Input in, float dt) {
    float steer = !!(in.held & LEFT) - !!(in.held & RIGHT);
    p->lean = lc_approach(p->lean, steer, dt * 5);
    if (!p->slide) {
        p->heading += p->lean * dt * (110 * LC_PI / 180);
    }
    V f = lc_forward(p->heading), old = p->pos,
      to = lc_add(old, lc_mul(lc_add(lc_mul(f, p->speed), p->drift), dt));
    p->drift = lc_limit(p->drift, fmaxf(0, lc_length(p->drift) - 12 * dt));
    V wheel = axle(p);
    if (p->slide || lc_length(lc_add(to, wheel)) >= 95.58f || lc_length(lc_sub(to, wheel)) >= 95.58f) {
        V n = lc_direction(to);
        if (!p->slide) {
            float side = lc_dot(f, flank(n));
            p->slide = fabsf(side) < .001f ? (p->lean > 0 ? 1 : -1) : side > 0 ? 1 : -1;
            if (lc_dot(n, f) > .5f) {
                hit(p, r, id, 1);
            } else {
                p->heading = lc_bearing(lc_mul(flank(n), p->slide));
            }
            p->drift = (V){0};
        }
        slide(p, n, dt, &to, 95.58f);
    }
    float h = ground(to), before = p->height;
    if (h > before + .14f) {
        for (int j = 0; j < RAMPS; j++) {
            V u = lc_forward(ramp_angle(j)), d = lc_sub(to, ramp(j));
            float z = lc_dot(d, u);
            if (z < 0 || z > 7 || fabsf(lc_cross(d, u)) > 2.4f) {
                continue;
            }
            bool back = lc_dot(lc_sub(old, ramp(j)), u) > 7;
            V tangent = back ? flank(u) : u;
            if (lc_dot(f, tangent) < 0) {
                tangent = lc_mul(tangent, -1);
            }
            if (lc_dot(f, tangent) < .707106f) {
                hit(p, r, id, 1);
            }
            if (h - before > .45f) {
                p->heading = lc_bearing(tangent);
                to = lc_add(old, lc_mul(tangent, p->speed * dt));
                h = ground(to);
            }
            break;
        }
    }
    if (!p->flying && before - h > .14f) {
        p->flying = true;
        p->vertical = fmaxf(0, p->vertical);
    }
    if (p->flying) {
        p->height += p->vertical * dt;
        p->vertical -= 19 * dt;
        if (!id && p->vertical < 0 && p->vertical + 19 * dt >= 0) {
            lc_sound(r, "descent");
        }
        if (p->height <= h) {
            p->flying = false;
            p->height = h;
            p->vertical = lc_clamp((h - ground(old)) / dt, 0, p->speed * .48f);
        }
    } else {
        p->height = h;
        p->vertical = (h - before) / dt;
    }
    float pitch = atan2f(p->vertical, p->speed);
    if (p->flying && pitch < 0) {
        pitch *= lc_clamp(p->height / 1.5f, 0, 1);
    }
    p->slope = lc_approach(p->slope, pitch, dt * 280 * LC_PI / 180);
    p->ram = h > 0 && !p->flying ? 0 : -1;
    p->pos = to;
}
static void trail_contact(Arena *a, Rider *p, unsigned id, LcRound *r) {
    V wheel = axle(p), front = lc_add(p->pos, wheel), back = lc_sub(p->pos, wheel);
    unsigned touching = 0;
    for (unsigned k = 0; k < r->count; k++) {
        const Rider *q = a->riders + k;
        for (int j = q->head - 1; j >= q->tail; j--) {
            const Wall *w = q->wall + j % SEGMENTS;
            if (k == id && r->time - w->birth < .39f) {
                continue;
            }
            if (fabsf(w->a.x - p->pos.x) > 5 || fabsf(w->a.z - p->pos.z) > 5) {
                continue;
            }
            if (fabsf(p->height - w->y) > 1.35f || lc_segment_gap(front, back, w->a, w->b) > .42f) {
                continue;
            }
            touching |= 1u << k;
            if (!(p->contacts & (1u << k))) {
                hit(p, r, id, 1);
                if (p->hp >= 3 && k != id) {
                    a->riders[k].kills++;
                    lc_highlight(r, k, "Light wall", 85);
                }
            }
            break;
        }
    }
    p->contacts = touching;
}
static void move(Arena *a, Rider *p, unsigned id, LcRound *r, Input input) {
    float old = p->heading;
    drive(p, id, r, input);
    int steps = (int)ceilf(p->speed * r->dt / .25f);
    for (int k = 0; k < steps && p->hp < 3; k++) {
        ride(p, id, r, input, r->dt / steps);
        trail_contact(a, p, id, r);
    }
    if (!id) {
        p->aim = wrap(p->aim + old - p->heading);
    }
    if (lc_dist(p->pos, p->lastPos) > 2.8f || (!(r->tick % 6) && lc_dist(p->pos, p->lastPos) > .05f)) {
        p->wall[p->head++ % SEGMENTS] = (Wall){p->lastPos, p->pos, (p->lastY + p->height) * .5f, r->time};
        p->lastPos = p->pos;
        p->lastY = p->height;
        if (p->head - p->tail > SEGMENTS) {
            p->tail++;
        }
    }
}
static void contacts(Arena *a, LcRound *r) {
    for (unsigned i = 0; i < r->count; i++) {
        Rider *p = a->riders + i;
        if (p->hp >= 3) {
            continue;
        }
        for (unsigned j = i + 1; j < r->count; j++) {
            Rider *q = a->riders + j;
            V A = axle(p), B = axle(q);
            if (q->hp >= 3 || fabsf(p->height - q->height) > 1.35f || lc_dist(p->pos, q->pos) > 2.55f ||
                lc_segment_gap(lc_sub(p->pos, A), lc_add(p->pos, A), lc_sub(q->pos, B), lc_add(q->pos, B)) >
                    .84f) {
                p->scrapes &= ~(1u << j);
                continue;
            }
            if (p->scrapes & (1u << j)) {
                continue;
            }
            V f = lc_forward(p->heading), g = lc_forward(q->heading), d = lc_sub(q->pos, p->pos);
            float dot = lc_dot(f, g);
            V forward = lc_direction(lc_add(f, lc_mul(g, dot < 0 ? -1 : 1))), side = flank(forward);
            if (lc_dot(side, d) < 0) {
                side = lc_mul(side, -1);
            }
            float lateral = lc_dot(side, d);
            if (fabsf(dot) < .707106f ||
                (dot < 0 && lateral < .6f && fabsf(lc_dot(d, forward)) > lateral)) {
                hit(p, r, i, 3);
                hit(q, r, j, 3);
                lc_highlight(r, i, "Head-on crash", 72);
                break;
            }
            p->scrapes |= 1u << j;
            V velocity = lc_sub(lc_mul(f, p->speed), lc_mul(g, q->speed));
            V shove = lc_mul(
                side, 2.4f + .5f * fmaxf(0, lc_dot(lc_add(velocity, lc_sub(p->drift, q->drift)), side)));
            p->drift = lc_sub(p->drift, shove);
            q->drift = lc_add(q->drift, shove);
            p->spark = q->spark = .14f;
            if (!i) {
                lc_sound(r, "bank");
            }
        }
    }
}
#include "flight.h"
