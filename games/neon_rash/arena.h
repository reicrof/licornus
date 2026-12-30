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
    float height, vy, life;
    int ignore;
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
    Wall wall[SEGMENTS];
} Rider;
typedef struct {
    Rider riders[LC_PLAYERS];
    unsigned watch;
    float blast;
    V center;
} Arena;
typedef LcInput Input;
static void hit(Rider *p, LcRound *r, unsigned id, int points) {
    if (p->hp >= 3 || (points == 1 && r->time - p->lastHit < .1f)) {
        return;
    }
    p->lastHit = r->time;
    p->hitFlash = .24f;
    p->hp += points;
    lc_sound(r, "impact");
    if (p->hp >= 3) {
        p->hp = 3;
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
    if (danger) {
        buttons |= lc_cross(f, p->pos) > 0 ? RIGHT : LEFT;
        if (p->energy > .3f && p->height < .15f) {
            pressed = ACTION;
        }
    } else if (fabsf(delta) > .23f) {
        buttons |= delta > 0 ? RIGHT : LEFT;
    }
    if (gap > 50 && p->energy > .6f) {
        buttons |= BOOST;
    }
    if (!p->disc.active && gap < 64 && fabsf(delta) < 1.2f && p->charge < .3f) {
        buttons |= THROW;
    }
    if (p->disc.active && p->disc.life < 2.2f) {
        buttons |= RECALL;
    }
    for (unsigned j = 0; j < r->count; j++) {
        if (j != id && a->riders[j].disc.active && lc_dist(a->riders[j].disc.pos, p->pos) < 10) {
            buttons |= GUARD;
        }
    }
    return (Input){.held = buttons, .pressed = pressed, .yaw = lc_clamp(delta - p->aim, -.04f, .04f)};
}
static void move(Arena *a, Rider *p, unsigned id, LcRound *r, Input input) {
    float dt = r->dt;
    unsigned held = input.held;
    p->hitFlash -= dt;
    p->thrown -= dt;
    p->boostDelay -= dt;
    p->heading += ((!!(held & RIGHT)) - (!!(held & LEFT))) * 2.5f * dt;
    bool boost = (held & BOOST) && p->energy > dt * .2f;
    if (boost) {
        p->energy -= dt * .2f;
        p->boostDelay = .45f;
    }
    if ((input.pressed & ACTION) && p->energy >= .25f) {
        p->vertical = fminf(20.52f, fmaxf(0, p->vertical) + 9);
        p->energy -= .25f;
        p->boostDelay = .5f;
    } else if ((held & ACTION) && p->energy > dt * .65f) {
        p->energy -= dt * .65f;
        p->vertical = fminf(20.52f, p->vertical + 40 * dt);
        p->boostDelay = .5f;
    }
    if (p->boostDelay <= 0) {
        p->energy = fminf(1, p->energy + dt * .26f);
    }
    p->speed = fminf(24, 18 * r->time) + fmaxf(0, r->time - 90) * .8f;
    if (boost) {
        p->speed *= 1.3f;
    }
    V f = lc_forward(p->heading), old = p->pos, to = lc_add(old, lc_mul(f, dt * p->speed));
    p->vertical -= 19 * dt;
    p->height = fmaxf(0, p->height + p->vertical * dt);
    if (p->height <= 0) {
        p->vertical = 0;
    }
    if (lc_length(to) > 95.58f) {
        V normal = lc_direction(to);
        to = lc_mul(normal, 95.52f);
        // Carry speed along the rim, preserving the steering side during contact.
        V tangent = {normal.z, -normal.x};
        if (p->slide == 0) {
            p->slide = (held & RIGHT) ? 1 : (held & LEFT) ? -1 : lc_dot(f, tangent) > 0 ? 1 : -1;
            if (lc_dot(f, normal) > .7071f) {
                hit(p, r, id, 1);
            }
        }
        tangent = lc_mul(tangent, p->slide);
        to = lc_mul(lc_direction(lc_add(old, lc_mul(tangent, p->speed * dt))), 95.57f);
        float turn = lc_bearing(tangent) - p->heading;
        p->heading += lc_clamp(atan2f(sinf(turn), cosf(turn)), -dt * 8, dt * 8);
    } else {
        p->slide = 0;
    }
    int on = -1;
    for (int j = 0; j < RAMPS; j++) {
        V u = lc_forward(ramp_angle(j)), d = lc_sub(to, ramp(j));
        float along = lc_dot(d, u);
        if (along < 0 || along > 7 || fabsf(lc_cross(d, u)) > 2.4f) {
            continue;
        }
        float surface = .48f * along;
        if (surface > p->height + .21f && j != p->ram) {
            hit(p, r, id, 1);
            if (surface - p->height <= .45f) {
                p->vertical = 5;
                p->height = surface + .04f;
                break;
            }
            V tangent = lc_dot(lc_sub(old, ramp(j)), u) > 7 ? (V){u.z, -u.x} : u;
            if (lc_dot(tangent, f) < 0) {
                tangent = lc_mul(tangent, -1);
            }
            p->heading = lc_bearing(tangent);
            to = lc_add(old, lc_mul(tangent, p->speed * dt));
            break;
        }
        if (surface >= p->height - .04f) {
            p->height = surface;
            p->vertical = 0;
            on = j;
        }
    }
    if (on < 0 && p->ram >= 0 && p->height > 2.9f) {
        p->vertical = fmaxf(p->vertical, .48f * p->speed);
    }
    p->ram = on;
    if (wallhit(a, r, id, old, to, p->height)) {
        hit(p, r, id, 1);
    }
    p->pos = to;
    if (lc_dist(to, p->lastPos) > 2.8f || ((r->tick % 6) == 0 && lc_dist(to, p->lastPos) > .05f)) {
        p->wall[p->head++ % SEGMENTS] = (Wall){p->lastPos, to, p->lastY, r->time};
        p->lastPos = to;
        p->lastY = p->height;
        if (p->head - p->tail > SEGMENTS) {
            p->tail++;
        }
    }
}
static void equipment(Rider *p, Input in, LcRound *r) {
    unsigned held = in.held;
    p->aim = lc_clamp(p->aim + in.yaw + ((!!(held & AIM_RIGHT)) - (!!(held & AIM_LEFT))) * r->dt * 2,
                      -.524f, 1.658f);
    p->pitch = lc_clamp(p->pitch + in.pitch + ((!!(held & AIM_UP)) - (!!(held & AIM_DOWN))) * r->dt, -.785f,
                        .785f);
    bool raising = (held & GUARD) && !p->empty && p->thrown <= 0;
    p->raise = lc_clamp(p->raise + (raising ? 5 : -5) * r->dt, 0, 1);
    p->guard = raising && p->raise >= .999f;
    p->battery = lc_clamp(p->battery + (p->guard ? -1.f / 6 : .1f) * r->dt, 0, 1);
    if (p->battery <= 0) {
        p->empty = true;
        p->guard = false;
    }
    if (p->battery >= .99f) {
        p->empty = false;
    }
    if (!(held & RECALL)) {
        p->wasRecall = false;
    }
    p->recall = (held & RECALL) && !p->wasRecall;
    if (!(held & THROW)) {
        p->release = false;
    }
    p->respawn = fmaxf(0, p->respawn - r->dt);
    if (p->disc.active || p->release || p->respawn > 0) {
        return;
    }
    if (held & THROW) {
        p->charge = fminf(1, p->charge + r->dt / 5);
        return;
    }
    if (p->charge > 0) {
        V axis = lc_forward(p->heading + p->aim);
        float speed = 18 + 45 * p->charge;
        p->disc =
            (Disc){true,
                   lc_add(p->pos, lc_mul(axis, 1.7f)),
                   lc_add(lc_mul(axis, speed * cosf(p->pitch)), lc_mul(lc_forward(p->heading), p->speed)),
                   p->height + 1.1f,
                   speed * sinf(p->pitch),
                   4,
                   -1};
        p->wasRecall = (held & RECALL) != 0;
        p->guard = false;
        p->raise = 0;
        p->thrown = .36f;
        p->charge = 0;
        lc_sound(r, "launch");
    }
}
static void projectile(Arena *a, LcRound *r, unsigned owner) {
    Rider *p = a->riders + owner;
    float clock = fminf(r->time, 90) + (p->hp >= 3 ? fmaxf(0, r->time - fmaxf(p->rideEnd, 90)) : 0);
    while (p->tail < p->head && clock - p->wall[p->tail % SEGMENTS].birth > 8) {
        p->tail++;
    }
    if (!owner) {
        a->blast -= r->dt;
    }
    Disc *d = &p->disc;
    if (!d->active) {
        return;
    }
    d->life -= r->dt;
    bool recall = (p->recall && d->life < 3.78f && lc_dist(d->pos, p->pos) < 96) || d->life <= 0;
    if (recall) {
        V dir = lc_sub(p->pos, d->pos);
        if (lc_length(dir) < 1.65f || d->life < -5) {
            d->active = false;
            p->thrown = .19f;
            lc_sound(r, "catch");
            return;
        }
        d->v = lc_mul(lc_direction(dir), p->speed + 52);
        d->vy = (p->height + 1 - d->height) * 6;
    }
    if (!recall) {
        d->v = lc_mul(d->v, 1 - .08f * r->dt);
    }
    V to = lc_add(d->pos, lc_mul(d->v, r->dt));
    d->height += d->vy * r->dt;
    if (d->height < .1f) {
        d->height = .11f;
        d->vy = fabsf(d->vy);
    }
    if (lc_length(to) > 96) {
        d->v = lc_reflect(d->v, lc_direction(to));
        to = lc_mul(lc_direction(to), 95.95f);
    }
    Wall *w = recall ? NULL : wallhit(a, r, -1, d->pos, to, d->height);
    if (w) {
        V tangent = lc_direction(lc_sub(w->b, w->a));
        d->v = lc_reflect(d->v, (V){-tangent.z, tangent.x});
        to = d->pos;
    }
    for (int i = 0; i < RAMPS; i++) {
        V axis = lc_forward(ramp_angle(i)), offset = lc_sub(to, ramp(i));
        float u = lc_dot(axis, offset);
        if (u > 0 && u < 7 && fabsf(lc_cross(axis, offset)) < 2.4f && d->height < .48f * u) {
            d->height = .48f * u + .11f;
            d->vy = fabsf(d->vy) + 6;
        }
    }
    for (unsigned j = owner + 1; j < r->count; j++) {
        Disc *other = &a->riders[j].disc;
        if (!other->active) {
            continue;
        }
        // Relative swept motion avoids tunneling at opposing launch speeds.
        V start = lc_sub(d->pos, other->pos), travel = lc_sub(lc_sub(to, d->pos), lc_mul(other->v, r->dt));
        float t;
        if (lc_sweep(start, travel, &t) > .65f || fabsf(other->height - d->height) > .7f) {
            continue;
        }
        to = lc_add(d->pos, lc_mul(lc_sub(to, d->pos), t));
        p->respawn = a->riders[j].respawn = 5;
        p->release = a->riders[j].release = true;
        d->active = other->active = false;
        a->center = to;
        a->blast = .23f;
        lc_highlight(r, owner, "Disc clash", 99);
        for (unsigned k = 0; k < r->count; k++) {
            Rider *q = a->riders + k;
            V rel = lc_sub(to, q->pos), axis = lc_forward(q->heading);
            float y = d->height - q->height;
            if (hypotf(lc_length(lc_sub(rel, lc_mul(axis, lc_clamp(lc_dot(rel, axis), -.825f, .825f)))),
                       y - lc_clamp(y, .42f, 1.47f)) < 3.42f) {
                hit(q, r, k, 2);
            }
        }
        return;
    }
    for (unsigned j = 0; j < r->count; j++) {
        Rider *q = a->riders + j;
        if (q->hp >= 3 || (j == owner && (d->life > 3.78f || recall))) {
            continue;
        }
        V m = lc_sub(to, q->pos);
        float distance = lc_length(m);
        if (distance > 2) {
            if (d->ignore == (int)j) {
                d->ignore = -1;
            }
            continue;
        }
        if (d->ignore == (int)j || fabsf(d->height - q->height - 1) > .98f) {
            continue;
        }
        V shield = lc_direction(m);
        if (q->guard && d->height - q->height >= .42f && lc_dot(d->v, shield) < 0) {
            d->v = lc_reflect(d->v, shield);
            d->ignore = j;
            lc_highlight(r, j, "Deflected", 80);
            break;
        }
        if (distance < 1.14f && lc_length(d->v) >= 8) {
            hit(q, r, j, 2);
            d->active = false;
            lc_highlight(r, owner, "Disc strike", 86);
            return;
        }
    }
    d->pos = to;
}
