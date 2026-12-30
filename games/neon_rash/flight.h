#pragma once
static LcVec position(const Disc *d) { return lc_xyz(d->pos, d->height); }
static LcVec velocity(const Disc *d) { return lc_xyz(d->v, d->vy); }
static LcVec hand(const Rider *p) {
    V forward = lc_forward(p->heading);
    return lc_xyz(lc_add(p->pos, lc_add(lc_mul(flank(forward), .57f), lc_mul(forward, .48f))),
                  p->height + 1.15f);
}
static LcVec sight(const Rider *p) {
    return lc_aim(LC_PI - p->heading - lc_clamp(p->aim, -95 * LC_PI / 180, LC_PI / 6),
                  lc_clamp(p->pitch, -LC_PI / 4, LC_PI / 4));
}
static void equipment(Rider *p, Input in, LcRound *r) {
    unsigned held = in.held;
    p->aim = lc_wrap_angle(p->aim - in.yaw + (!!(held & AIM_LEFT) - !!(held & AIM_RIGHT)) * r->dt * 2);
    p->pitch =
        lc_clamp(p->pitch + in.pitch + (!!(held & AIM_UP) - !!(held & AIM_DOWN)) * r->dt, -1.117f, 1.047f);
    if (!(held & GUARD)) {
        p->empty = false;
    }
    bool raising = (held & GUARD) && !p->empty && p->thrown <= .16f;
    p->raise = lc_approach(p->raise, raising ? 1 : 0, 5 * r->dt);
    p->guard = raising && p->raise >= .9999f;
    p->battery = lc_ion_battery(p->battery, p->guard, r->dt);
    if (p->battery <= .00001f) {
        p->empty = true;
        p->guard = false;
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
        if (!p->charge && in.active) {
            lc_sound(r, "charge");
        }
        p->charge = lc_ion_charge(p->charge, r->dt);
    } else if (p->charge > 0) {
        float speed = lc_ion_launch(p->charge);
        LcVec from = hand(p), v = lc_vadd(lc_vmul(sight(p), speed),
                                          lc_xyz(lc_mul(lc_forward(p->heading), p->speed), p->vertical));
        p->disc = (Disc){.active = true,
                         .pos = lc_xz(from),
                         .v = lc_xz(v),
                         .height = from.y,
                         .vy = v.y,
                         .ignore = -1,
                         .budget = speed};
        p->wasRecall = (held & RECALL) != 0;
        p->recall = false;
        p->guard = false;
        p->raise = 0;
        p->thrown = .36f;
        p->charge = 0;
        lc_sound(r, "launch");
    }
}

typedef struct {
    float t;
    LcVec normal;
    int seat, block;
} Flight;
static void surface(Flight *f, LcVec d, LcVec n, float gap) {
    float speed = lc_vdot(d, n);
    if (speed < -.000001f) {
        float t = fmaxf(0, gap / -speed);
        if (t < f->t && t <= 1) {
            f->normal = n;
            f->t = t;
        }
    }
}
// Return the first intersection along a sloped ray. Recall also checks this
// independently of velocity, so the player cannot pull through a light wall.
static float ribbon(const Arena *a, const LcRound *r, LcVec start, LcVec delta, LcVec *normal) {
    float t = 2;
    V d = lc_xz(delta);
    for (unsigned k = 0; k < r->count; k++) {
        const Rider *p = a->riders + k;
        for (int j = p->tail; j < p->head; j++) {
            const Wall *w = p->wall + j % SEGMENTS;
            V e = lc_sub(w->b, w->a), m = lc_sub(w->a, lc_xz(start));
            float det = lc_cross(d, e);
            if (fabsf(det) < .000001f) {
                continue;
            }
            float fraction = lc_cross(m, e) / det, along = lc_cross(m, d) / det;
            if (fraction <= 0 || fraction >= t || fraction > 1 || along < 0 || along > 1) {
                continue;
            }
            float y = start.y + delta.y * fraction - w->y;
            if (y < 0 || y > 1.35f) {
                continue;
            }
            t = fraction;
            if (normal) {
                *normal = lc_xyz(lc_direction(flank(e)), 0);
            }
        }
    }
    return t;
}
static void course(Flight *f, LcVec at, LcVec v) {
    surface(f, v, (LcVec){0, 1, 0}, at.y - .07f);
    LcVec end = lc_vadd(at, v);
    V n = lc_direction(lc_xz(end));
    float radius = lc_dot(lc_xz(at), n);
    if (lc_length(lc_xz(end)) >= 96) {
        surface(f, v, lc_xyz(lc_mul(n, -1), 0), 96 - radius);
    }
    if (end.y > 13.326f) {
        const float rad[] = {96, 85.286f, 47.974f, 0}, h[] = {13.326f, 28.8f, 44.274f, 55.326f};
        for (int i = 0; i < 3; i++) {
            float m = (h[i + 1] - h[i]) / (rad[i] - rad[i + 1]);
            LcVec normal = lc_vunit(lc_xyz(lc_mul(n, -m), -1));
            surface(f, v, normal, (h[i] + (rad[i] - radius) * m - at.y) * -normal.y);
        }
    }
    for (int i = 0; i < RAMPS; i++) {
        V axis = lc_forward(ramp_angle(i)), base = ramp(i);
        V a = lc_sub(lc_xz(at), base), b = lc_sub(lc_xz(end), base);
        float z = lc_dot(b, axis), x = lc_dot(b, flank(axis));
        if (z < 0 || z > 7 || fabsf(x) > 2.4f || end.y > z * .48f + .07f) {
            continue;
        }
        if (lc_dot(a, axis) > 7) {
            surface(f, v, lc_xyz(axis, 0), lc_dot(a, axis) - 7);
        } else if (fabsf(lc_dot(a, flank(axis))) > 2.4f) {
            V side = lc_mul(flank(axis), x > 0 ? 1 : -1);
            surface(f, v, lc_xyz(side, 0), lc_dot(a, side) - 2.4f);
        } else {
            LcVec normal = lc_vunit(lc_xyz(lc_mul(axis, -.48f), 1));
            surface(f, v, normal, (at.y - .07f - .48f * lc_dot(a, axis)) * normal.y);
        }
    }
}
// Mesh-space wheel rims leave the hubs open for a trick shot.
static float hull(LcVec a, LcVec d) {
    float t = lc_cast_sphere(lc_vsub(a, (LcVec){0, 1.07f, 0}), d, .49f);
    t = fminf(t, lc_cast_rounded_box(lc_vsub(a, (LcVec){0, .58f, 0}), d, (LcVec){.15f, .17f, .4f}, .12f));
    if (fminf(a.y, a.y + d.y) > .92f) {
        return t;
    }
    for (int wheel = -1; wheel <= 1; wheel += 2) {
        for (int k = 0; k < 16; k++) {
            float theta = k * LC_PI / 8;
            LcVec c = {0, .43f + .365f * cosf(theta), wheel * .86f + .365f * sinf(theta)};
            t = fminf(t, lc_cast_sphere(lc_vsub(a, c), d, .122f));
        }
    }
    return t;
}
static void intercept(Flight *f, const Rider *p, LcVec at, LcVec delta, bool catching, bool lethal,
                      int seat) {
    LcVec base = lc_xyz(p->pos, p->height);
    if (lc_vlength(lc_vsub(at, base)) > 3 + lc_vlength(delta)) {
        return;
    }
    V forward = lc_forward(p->heading), side = flank(forward);
    V m = lc_sub(lc_xz(at), p->pos);
    LcVec a = {lc_dot(m, side), at.y - p->height, lc_dot(m, forward)};
    LcVec v = {lc_dot(lc_xz(delta), side), delta.y, lc_dot(lc_xz(delta), forward)};
    if (!catching && p->guard) {
        LcVec o = lc_vsub(a, (LcVec){0, .85f, 0});
        float t = lc_cast_rounded_box(o, v, (LcVec){.2f, .34f, 1.22f}, .36f);
        if (t < f->t && lc_vdot(o, v) < 0) {
            LcVec q = lc_vadd(o, lc_vmul(v, t));
            LcVec n = lc_vunit(lc_vsub(q, (LcVec){lc_clamp(q.x, -.2f, .2f), lc_clamp(q.y, -.34f, .34f),
                                                  lc_clamp(q.z, -1.22f, 1.22f)}));
            LcVec face = lc_xyz(lc_add(lc_mul(side, n.x), lc_mul(forward, n.z)), n.y);
            *f = (Flight){t, lc_vunit(lc_vsub(face, lc_vunit(delta))), -1, seat};
            return;
        }
    }
    if (!lethal && !catching) {
        return;
    }
    float t = catching ? lc_cast_sphere(lc_vsub(at, hand(p)), delta, .49f) : hull(a, v);
    if (t < f->t) {
        *f = (Flight){.t = t, .seat = seat, .block = -1};
    }
}
static bool clash(Arena *a, LcRound *r, unsigned id, LcVec start, LcVec v, float limit) {
    Rider *p = a->riders + id;
    for (unsigned j = id + 1; j < r->count; j++) {
        Rider *q = a->riders + j;
        if (!q->disc.active) {
            continue;
        }
        float t = lc_cast_sphere(lc_vsub(start, position(&q->disc)),
                                 lc_vsub(v, lc_vmul(velocity(&q->disc), r->dt)), .72f);
        if (t > limit || t > 1) {
            continue;
        }
        LcVec center = lc_vadd(start, lc_vmul(v, t));
        a->blast = .23f;
        a->center = lc_xz(center);
        a->blastY = center.y;
        p->disc.active = q->disc.active = false;
        p->respawn = q->respawn = 5;
        p->release = q->release = p->wasRecall = q->wasRecall = true;
        lc_highlight(r, id, "Disc clash", 99);
        lc_sound(r, "crash");
        for (unsigned k = 0; k < r->count; k++) {
            Rider *b = a->riders + k;
            V wheel = axle(b);
            float dist = lc_sweep(lc_sub(lc_sub(b->pos, wheel), a->center), lc_mul(wheel, 2), NULL);
            float y = center.y - b->height;
            if (b->hp < 3 && hypotf(dist, y - lc_clamp(y, .42f, 1.47f)) < 3.42f) {
                hit(b, r, k, 2);
                if (b->hp >= 3) {
                    (k == id ? q : p)->kills++;
                }
            }
        }
        return true;
    }
    return false;
}
static void projectile(Arena *a, LcRound *r, unsigned id) {
    Rider *p = a->riders + id;
    float clock = fminf(r->time, 90) + (p->hp >= 3 ? fmaxf(0, r->time - fmaxf(p->rideEnd, 90)) : 0);
    while (p->tail < p->head && clock - p->wall[p->tail % SEGMENTS].birth > 8) {
        p->tail++;
    }
    if (!id) {
        a->blast -= r->dt;
    }
    Disc *d = &p->disc;
    if (!d->active) {
        return;
    }
    d->age += r->dt;
    LcVec at = position(d), vel = velocity(d), pull = lc_vsub(hand(p), at);
    d->blocked = p->recall && (lc_vlength(pull) > 96 || ribbon(a, r, at, pull, NULL) <= 1);
    d->pulling = p->recall && !d->blocked && d->age > .22f;
    if (d->pulling) {
        LcVec drift = lc_xyz(lc_mul(lc_forward(p->heading), p->speed), 0);
        vel = lc_vadd(drift, lc_ion_return(lc_vsub(vel, drift), pull, r->dt));
        d->budget = -1;
    } else {
        vel = lc_ion_flight(vel, &d->budget, r->dt);
    }
    LcVec v = lc_vmul(vel, r->dt);
    Flight f = {.t = 2, .seat = -1, .block = -1};
    f.t = ribbon(a, r, at, v, &f.normal);
    if (lc_vdot(f.normal, v) > 0) {
        f.normal = lc_vmul(f.normal, -1);
    }
    course(&f, at, v);
    for (unsigned i = 0; i < r->count; i++) {
        const Rider *q = a->riders + i;
        if (q->hp >= 3 || (i == id && d->age < .22f)) {
            continue;
        }
        if (d->ignore == (int)i) {
            if (lc_dist(q->pos, d->pos) < 1.8f) {
                continue;
            }
            d->ignore = -1;
        }
        intercept(&f, q, at, v, i == id && d->pulling, lc_vlength(vel) >= 8, i);
    }
    if (clash(a, r, id, at, v, f.t)) {
        return;
    }
    if (f.seat >= 0) {
        d->active = false;
        if ((unsigned)f.seat == id && d->pulling) {
            p->thrown = .19f;
            if (!id) {
                lc_sound(r, "catch");
            }
        } else {
            Rider *q = a->riders + f.seat;
            unsigned credit = d->credit ? d->credit - 1 : id;
            hit(q, r, f.seat, 2);
            if (q->hp >= 3 && credit != (unsigned)f.seat) {
                a->riders[credit].kills++;
            }
            lc_highlight(r, credit,
                         d->credit    ? "Counter strike"
                         : d->pulling ? "Return strike"
                                      : "Disc strike",
                         86);
        }
        return;
    }
    at = lc_vadd(at, lc_vmul(v, fminf(f.t, 1)));
    if (f.t <= 1) {
        at = lc_vadd(at, lc_vmul(f.normal, .002f));
        float cost = lc_vdot(vel, f.normal);
        vel = lc_vreflect(vel, f.normal);
        if (d->pulling) {
            vel = lc_vmul(vel, .35f);
        } else if (f.normal.y > .5f) {
            if (d->budget > 0) {
                vel = lc_vmul(lc_vunit(vel), fminf(lc_vlength(vel), d->budget));
            } else {
                vel = lc_vadd(vel, lc_vmul(f.normal, cost));
            }
        }
        if (f.block >= 0) {
            d->credit = f.block + 1;
            d->ignore = f.block;
            a->riders[f.block].blocks++;
            a->riders[f.block].spark = .14f;
            lc_highlight(r, f.block, "Deflected", 80);
        }
        if (fabsf(cost) > 1 && (!id || !f.block)) {
            lc_sound(r, "bank");
        }
    }
    d->pos = lc_xz(at);
    d->height = fmaxf(.07f, at.y);
    d->v = lc_xz(vel);
    d->vy = vel.y;
}
