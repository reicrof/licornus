#pragma once
static LcVec local(LcVec v, float yaw) { return lc_xyz(lc_rotate(lc_xz(v), yaw), v.y); }
static LcVec roof(LcVec p, float y) {
    p = world(p);
    p.y += y;
    return p;
}
static float rock_hit(const Danger *d, LcVec origin, LcVec delta, float pad) {
    if (d->ice || d->gone) {
        return 2;
    }
    float a = heading(d->at.z);
    LcVec at = road(d->at.x, 0, d->at.z);
    LcVec p = local(lc_vsub(origin, at), a), v = local(delta, a);
    if (sweep_box(lc_vsub(p, (LcVec){0, 2.25f, 0}), v, (LcVec){1.05f + pad, 2.25f + pad, 1.05f + pad}) >
        1) {
        return 2;
    }
    LcVec ring[6], ridge[6], tip = {.1365f, 4.5f, -.084f};
    for (int j = 0; j < 6; j++) {
        float u = j * LC_PI / 3;
        ring[j] = (LcVec){1.05f * cosf(u), 0, 1.05f * sinf(u)};
        ridge[j] = lc_vmul(ring[j], .64f);
        ridge[j].y = 4.5f * (j % 2 ? .8f : .69f);
    }
    float t = 2;
    for (int i = 0; i < 6; i++) {
        int j = (i + 1) % 6;
        t = fminf(t, lc_cast_triangle(p, v, pad, ring[i], ring[j], ridge[i]));
        t = fminf(t, lc_cast_triangle(p, v, pad, ring[j], ridge[j], ridge[i]));
        t = fminf(t, lc_cast_triangle(p, v, pad, ridge[i], ridge[j], tip));
    }
    return t;
}
// Project onto the visible surface. The actual shot travels flat from the roof.
static LcVec aim_hook(const Race *g, LcVec ray) {
    LcVec travel = lc_vmul(ray, 300);
    float f = travel.y < -.0001f ? -g->eye.y / travel.y : 2;
    if (!g->clean) {
        for (int k = 0; k < g->hazards; k++) {
            f = fminf(f, rock_hit(g->hazard + k, g->eye, travel, 0));
        }
    }
    for (int k = 1; k < g->n; k++) {
        const Car *p = g->car + k;
        if (p->finish) {
            continue;
        }
        float a = heading(p->p.z) + p->yaw;
        f = fminf(f, sweep_box(local(lc_vsub(g->eye, roof(p->p, .625f)), a), local(travel, a),
                               (LcVec){1.1f, .625f, 2.2f}));
    }
    LcVec d = f >= 2 ? ray : lc_vsub(lc_vadd(g->eye, lc_vmul(travel, f)), world(g->car->p));
    d.y = 0;
    return lc_vlength(d) < .01f ? forward(g->car->p.z) : lc_vunit(d);
}
static LcXZ aim_missile(const Race *g, LcVec ray) {
    float z = g->car->p.z, near = fminf(z + 20, FINISH), far = fminf(z + 160, FINISH);
    LcVec point =
        ray.y < -.00001f ? lc_vadd(g->eye, lc_vmul(ray, -g->eye.y / ray.y)) : road(g->car->p.x, 0, far);
    float best = 1.e12f, at = near;
    for (float d = near; d <= far + 2; d += 2) {
        float t = fminf(d, far);
        LcVec v = lc_vsub(point, road(0, 0, t));
        float dist = lc_vdot(v, v);
        if (dist < best) {
            best = dist;
            at = t;
        }
    }
    at = lc_clamp(at + lc_vdot(forward(at), lc_vsub(point, road(0, 0, at))), near, far);
    LcVec f = forward(at);
    float bound = width(at) - .3f;
    float x = lc_vdot((LcVec){-f.z, 0, f.x}, lc_vsub(point, road(0, 0, at)));
    return (LcXZ){lc_clamp(x, -bound, bound), at};
}
static bool armed(const Car *p, int t, int weapon) {
    if (p->finish || p->flip > t || p->end[weapon] <= t) {
        return false;
    }
    if (weapon == MISSILE) {
        return !p->shot.land || p->shot.land < t;
    }
    return p->tries && p->rearm <= t && !p->cable.flying &&
           (!p->cable.latched || p->cable.other >= 0 || p->cable.latched + 90 <= t);
}
static LcXZ target(LcXZ from, LcXZ goal, int k) {
    LcXZ p = lc_add(goal, lc_mul(lc_direction(lc_sub(goal, from)), 6 * k));
    p.z = fminf(FINISH, p.z);
    float w = width(p.z);
    p.x = lc_clamp(p.x, -w, w);
    return p;
}
static void shoot(Race *g, LcRound *r, int i, int weapon, LcVec dir, LcXZ goal) {
    Car *p = g->car + i;
    if (!armed(p, g->t, weapon)) {
        return;
    }
    if (weapon == MISSILE) {
        float distance = goal.z - p->p.z;
        if (distance < 19.9999f || distance > 160.0001f || goal.z > FINISH ||
            fabsf(goal.x) > width(goal.z)) {
            return;
        }
        p->shot = (Volley){.origin = roof(p->p, 1.25f), .land = g->t + 69};
        for (int j = 0; j < 3; j++) {
            p->shot.target[j] = target(lc_xz(p->p), goal, j);
        }
    } else {
        dir.y = 0;
        if (lc_vlength(dir) < .001f) {
            return;
        }
        LcVec at = roof(p->p, 1.25f);
        p->cable = (Cable){.flying = true,
                           .origin = at,
                           .end = at,
                           .dir = lc_vunit(dir),
                           .attempts = p->tries,
                           .expiry = p->end[HOOK],
                           .serial = p->armed};
        p->rearm = g->t + 180;
        p->tries = 0;
    }
    p->end[weapon] = 0;
    event(g, r, i, "jump", tint[weapon]);
}
static void input(Race *g, LcRound *r) {
    Car *p = g->car;
    int t = g->t;
    if (!r->inputActive || p->finish) {
        g->aiming = 0;
        return;
    }
    unsigned button = r->pressed & SECONDARY ? SECONDARY : r->pressed & PRIMARY;
    if (button) {
        int w = button == PRIMARY && armed(p, t, MISSILE) ? MISSILE : armed(p, t, HOOK) ? HOOK : 0;
        if (w) {
            g->aiming = w;
            g->button = button;
        } else if (button == PRIMARY && t >= p->horn) {
            p->horn = t + 36;
            lc_sound(r, "horn");
        }
    }
    if (!g->aiming) {
        return;
    }
    if (!armed(p, t, g->aiming)) {
        g->aiming = 0;
        return;
    }
    LcVec ray = lc_ray(lc_vsub(g->look, g->eye), g->fov, 16.f / 9, r->pointer);
    if (g->aiming == HOOK) {
        g->aim = aim_hook(g, ray);
    } else {
        g->target = aim_missile(g, ray);
    }
    g->aimOK = r->pointer.inside && (g->aiming == HOOK || g->target.z >= p->p.z + 19.9999f);
    if (r->released & g->button) {
        if (g->aimOK) {
            shoot(g, r, 0, g->aiming, g->aim, g->target);
        }
        g->aiming = 0;
    }
}
static void steal(Car *p, Car *q, int t) {
    int best = 0;
    const int types[] = {JUMP, MISSILE, HOOK};
    for (int j = 0; j < 3; j++) {
        int k = types[j];
        if (q->end[k] > t && q->end[k] > p->end[k] && q->end[k] > q->end[best]) {
            best = k;
        }
    }
    if (!best) {
        return;
    }
    p->end[best] = q->end[best];
    q->end[best] = 0;
    if (best == JUMP) {
        p->air = t;
        p->jumpStart = p->p.y;
        p->chain = q->chain = 0;
        q->p.y = 0;
    }
    if (best == HOOK) {
        p->armed++;
        p->tries = q->tries;
        q->tries = 0;
    }
}
static bool siphon(Race *g, int i, int victim) {
    Car *p = g->car + i, *q = g->car + victim;
    int t = g->t;
    if (!solid(q, t) || t < q->immune) {
        return false;
    }
    bool field = q->end[FIELD] > t;
    if (!field) {
        steal(p, q, t);
    }
    float delta = fminf(99 - p->speed, fminf(q->speed * .12f, 9) * (field ? .5f : 1));
    q->immune = t + 180;
    p->fast = q->slow = t + 90;
    p->plus = q->minus = delta;
    p->speed = fminf(p->speed + delta, top(g, p, t));
    q->speed = fmaxf(0, fminf(q->speed - delta, top(g, q, t)));
    return true;
}
static void sling(Race *g, int i, const Danger *d) {
    Car *p = g->car + i;
    Cable *c = &p->cable;
    float offset = d->at.x - p->p.x;
    float direction = fabsf(offset) > .5f   ? copysignf(1, offset)
                      : fabsf(p->p.x) > .5f ? -copysignf(1, p->p.x)
                      : i % 2               ? 1
                                            : -1;
    float limit = width(p->p.z + 152.9f) - 1.914f;
    if (limit - direction * p->p.x < 2.5f) {
        direction = -direction;
    }
    c->sweep = direction * lc_clamp(limit - direction * p->p.x, 0, 5);
    c->from = p->p.y;
    p->plus = 12;
    p->fast = g->t + 120;
    p->speed = fminf(top(g, p, g->t), p->speed + 12);
}
static void grapple(Race *g, LcRound *r, int i) {
    Car *p = g->car + i;
    Cable *c = &p->cable;
    if (!c->flying) {
        return;
    }
    if (p->finish || g->t < p->flip) {
        c->flying = false;
        return;
    }
    float range = fminf(3, 80 - c->age * 3);
    c->age++;
    LcVec v = lc_vmul(c->dir, range);
    float f = 2;
    int victim = -1, rock = -1;
    for (int j = 0; j < g->n; j++) {
        Car *q = g->car + j;
        if (i == j || q->finish || q->flip > g->t) {
            continue;
        }
        float a = heading(q->p.z) + q->yaw;
        LcVec q0 = roof(q->previous, .625f), delta = lc_vmul(lc_vsub(roof(q->p, .625f), q0), range / 3);
        float time = sweep_box(local(lc_vsub(c->end, q0), a), local(lc_vsub(v, delta), a),
                               (LcVec){1.28f, .805f, 2.38f});
        if (time < f) {
            victim = j;
            f = time;
        }
    }
    if (!g->clean) {
        for (int k = 0; k < g->hazards; k++) {
            Danger *d = g->hazard + k;
            if (fabsf(d->at.z - p->p.z) > 130) {
                continue;
            }
            float time = rock_hit(d, c->end, v, .18f);
            if (time < f - .000001f) {
                rock = k;
                victim = -1;
                f = time;
            }
        }
    }
    c->end = lc_vadd(c->end, lc_vmul(v, fminf(1, f)));
    if (f > 1 && c->age < 27) {
        return;
    }
    c->flying = false;
    p->rearm = g->t + 180;
    if (rock >= 0 || (victim >= 0 && siphon(g, i, victim))) {
        c->latched = g->t;
        c->other = victim;
        if (rock >= 0) {
            sling(g, i, g->hazard + rock);
        }
        p->latches++;
        event(g, r, i, "jump", tint[HOOK]);
        lc_highlight(r, i, rock >= 0 ? "Rock swing" : "Speed theft", 83);
        return;
    }
    if (c->attempts == 2 && p->armed == c->serial && !p->tries) {
        p->tries = 1;
        p->rearm = g->t + 21;
        p->end[HOOK] = c->expiry > p->rearm + 180 ? c->expiry : p->rearm + 180;
    }
}
static bool in_blast(LcVec p, LcXZ at) {
    float x = fmaxf(0, fabsf(p.x - at.x) - 1.1f), z = fmaxf(0, fabsf(p.z - at.z) - 2.2f);
    return x * x + z * z + p.y * p.y <= 2.75f * 2.75f;
}
static void missile(Race *g, LcRound *r, int i) {
    Car *p = g->car + i;
    if (p->shot.land != g->t) {
        return;
    }
    int hits = 0;
    for (int j = 0; j < g->n; j++) {
        Car *q = g->car + j;
        if (i == j || !solid(q, g->t)) {
            continue;
        }
        for (int k = 0; k < 3; k++) {
            if (in_blast(q->p, p->shot.target[k])) {
                impact(g, r, j, true);
                hits++;
                break;
            }
        }
    }
    if (hits) {
        lc_highlight(r, i, hits > 1 ? "Volley sweep" : "Solar strike", 89 + hits * 5);
        p->hits += hits;
    }
}
