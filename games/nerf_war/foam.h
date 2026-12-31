#pragma once
static void shot_sound(LcRound *r, int i, LcVec at, const char *sound) {
    if (i) {
        lc_sound_at(r, sound, at, 2, 30);
    } else {
        lc_sound(r, sound);
    }
}
static void score(Match *g, LcRound *r, Dart *dart, int j, double stamp) {
    int i = dart->owner;
    Player *p = g->player + i;
    int points = 1;
    if (dart->attack >= 0) {
        Attack *a = g->attack + dart->attack;
        if (a->victims & (1u << j)) {
            return;
        }
        a->victims |= 1u << j;
        points = 0;
        for (unsigned v = a->victims; v; v &= v - 1) {
            points++;
        }
    }
    p->score++;
    p->last = fmax(stamp, p->last);
    p->marked = g->tick + 15;
    g->player[j].tagged = g->tick + 13;
    if (!i) {
        lc_sound(r, "hitmarker");
    }
    lc_points(r, i, p->score);
    bool far = lc_dist(position(p), position(g->player + j)) > 15;
    if (points >= 2 || far) {
        lc_badge(r, i);
    }
    lc_highlight(r, i,
                 points > 1 ? "Multiple tags"
                 : far      ? "Long shot"
                            : "Foam tag",
                 points > 1 ? 90 + points
                 : far      ? 80
                            : 45);
}
// Sweep even the short distance between the eye and the muzzle. For the flight
// interval use each capsule's displacement relative to the dart.
static void flight(Match *g, LcRound *r, Dart *d, LcVec travel, bool moving) {
    Contact wall = solid_hit(d->at, travel, foam);
    float first = wall.time;
    int victim = -1;
    for (int j = 0; !d->spent && j < g->n; j++) {
        if (j == d->owner) {
            continue;
        }
        Player *p = g->player + j;
        LcXZ pos = moving ? p->previous : position(p);
        LcVec offset = lc_vsub(d->at, lc_xyz(pos, 0));
        LcVec delta = lc_vsub(travel, lc_xyz(lc_sub(position(p), pos), 0));
        float t = lc_cast_capsule(offset, delta, .35f + foam, .35f, 1.45f);
        if (t < first) {
            victim = j;
            first = t;
        }
    }
    d->at = lc_vadd(d->at, lc_vmul(travel, fminf(first, 1)));
    if (first > 1) {
        return;
    }
    // Only the outgoing dart tags. Keep the spent foam in the same sweep
    // until friction brings it to rest. A dart on a crate slides to its rim.
    LcVec n = wall.normal;
    if (victim >= 0) {
        score(g, r, d, victim, moving ? g->tick - 1 + first : g->tick);
        n = lc_vmul(lc_vunit(d->v), -1);
    }
    if (!d->spent) {
        d->ready = g->tick + 30;
        if (victim < 0) {
            bool wallHit = fabsf(n.y) < .2f;
            lc_mark(&g->prints, g->tick, wallHit ? LC_DART_WALL : LC_DART, lc_vsub(d->at, lc_vmul(n, foam)),
                    .147f, atan2f(n.x, n.z));
        }
    }
    d->spent = true;
    float speed = fmaxf(0, -lc_vdot(d->v, n));
    float bounce = victim >= 0 ? .092f : wall.kind == FLOOR ? .34f : .23f;
    LcVec tangent = lc_vadd(d->v, lc_vmul(n, speed));
    d->v = lc_vadd(lc_vmul(tangent, .62f), lc_vmul(n, bounce * speed));
    d->at = lc_vadd(d->at, lc_vmul(n, .0005f));
    if (n.y > .8f && d->v.y < .58f) {
        if (wall.kind == COVER) {
            // The arched foam nose tips rather than sticking to the flat top.
            LcXZ dir = lc_direction(lc_xz(d->v));
            if (!lc_length(dir)) {
                dir = lc_forward(d->id * 2.4f);
            }
            d->v = lc_xyz(lc_mul(dir, 2.1f), .14f);
        } else if (lc_length(lc_xz(d->v)) < .52f) {
            d->flying = false;
            d->v = (LcVec){0};
            d->at.y = foam;
        }
    }
}
static void launch(Match *g, LcRound *r, int i, int attack, LcVec at, LcVec dir, LcVec muzzle) {
    if (g->count >= DARTS) {
        return;
    }
    Dart *d = g->darts + g->count++;
    *d = (Dart){
        .at = at, .v = lc_vmul(dir, 30), .attack = attack, .owner = i, .flying = true, .id = ++g->id};
    flight(g, r, d, muzzle, false);
}
static void ricochet(Attack *a, LcVec v, Contact hit) {
    a->at = lc_vadd(a->at, lc_vmul(v, fminf(hit.time, 1)));
    if (!hit.kind) {
        return;
    }
    a->at = lc_vadd(a->at, lc_vmul(hit.normal, .001f));
    float inward = lc_vdot(a->v, hit.normal);
    if (inward < 0) {
        a->v = lc_vsub(a->v, lc_vmul(hit.normal, 1.45f * inward));
    }
}
static void grenade(Attack *a, float remaining) {
    for (int k = 0; k < 6 && remaining > 1.e-5f; k++) {
        LcVec v = lc_vmul(a->v, remaining);
        v.y -= 6 * remaining * remaining;
        Contact hit = solid_hit(a->at, v, .16f);
        float elapsed = remaining * fminf(1, hit.time);
        a->v.y -= 12 * elapsed;
        ricochet(a, v, hit);
        if (!hit.kind) {
            break;
        }
        remaining -= elapsed;
        if (hit.normal.y > .5f && a->v.y < .6f) {
            a->v.y = 0;
            a->v = lc_vmul(a->v, expf(-8 * remaining));
            LcVec step = lc_vmul(a->v, remaining);
            Contact side = solid_hit(a->at, step, .16f);
            a->at = lc_vadd(a->at, lc_vmul(step, fminf(1, side.time)));
            break;
        }
    }
}
static bool fire(Match *g, LcRound *r, int i) {
    Player *p = g->player + i;
    if (g->tick < p->reload || g->tick < p->swap || (!p->loaded && !p->weapon)) {
        return false;
    }
    LcVec dir = lc_aim(p->yaw, p->pitch), at = eye(p), muzzle = lc_vmul(dir, .5f);
    p->recoil = g->tick + 7;
    if (!p->weapon) {
        shot_sound(r, i, at, lc_rand(r, 1000) ? "shot" : "rare");
        p->loaded = false;
        launch(g, r, i, -1, at, dir, muzzle);
    } else {
        if (g->used >= SPECIALS) {
            return false;
        }
        int j = g->used++;
        Attack *a = g->attack + j;
        *a = (Attack){.owner = i, .at = at};
        p->swap = g->tick + 27;
        if (p->weapon == GRENADE) {
            a->v = lc_vmul(dir, 12);
            a->fuse = g->tick + 90;
            LcVec release = lc_vmul(dir, .35f);
            ricochet(a, release, solid_hit(at, release, .16f));
        } else {
            shot_sound(r, i, at, "blast");
            LcVec side = {cosf(p->yaw), 0, sinf(p->yaw)}, up = lc_vcross(side, dir);
            for (int k = 0; k < 12; k++) {
                float angle = unit(r) * 2 * LC_PI;
                float z = 1 - (1 - cosf(8 * LC_PI / 180)) * unit(r);
                LcVec n = lc_vadd(lc_vmul(side, cosf(angle)), lc_vmul(up, sinf(angle)));
                LcVec aim = lc_vadd(lc_vmul(dir, z), lc_vmul(n, sqrtf(1 - z * z)));
                launch(g, r, i, j, at, aim, lc_vadd(muzzle, lc_vmul(side, k % 2 ? .08f : -.08f)));
            }
            g->added += 12;
        }
    }
    return true;
}
static void projectiles(Match *g, LcRound *r) {
    const float dt = 1.f / 60;
    for (int i = 0; i < g->count; i++) {
        Dart *d = g->darts + i;
        if (!d->flying) {
            continue;
        }
        float gravity = d->spent ? 9.81f : 3.f;
        if (d->spent) {
            d->v = lc_vmul(d->v, expf(-1.7f * dt));
            d->tumble += dt * (5 + lc_vlength(d->v) * 2);
        }
        LcVec step = lc_vmul(d->v, dt);
        step.y -= .5f * gravity * dt * dt;
        d->v.y -= gravity * dt;
        flight(g, r, d, step, true);
    }
    for (int i = 0; i < g->used; i++) {
        Attack *a = g->attack + i;
        if (!a->fuse || g->tick > a->fuse) {
            continue;
        }
        grenade(a, dt);
        if (g->tick != a->fuse) {
            continue;
        }
        lc_sound_at(r, "boom", a->at, 2, 30);
        lc_mark(&g->prints, g->tick, LC_SCORCH, lc_xyz(lc_xz(a->at), 0), 1.15f, a->fuse * .12f);
        g->added += 24;
        for (int k = 0; k < 24; k++) {
            float f = (k + .5f) / 24, angle = k * 137.50776f * LC_PI / 180;
            LcVec dir = lc_aim(.5f * LC_PI + angle, f * f * LC_PI / 6);
            launch(g, r, a->owner, i, a->at, dir, (LcVec){0});
        }
    }
}
static void spawn(Match *g, LcRound *r) {
    if (g->tick < g->next || g->given >= SPECIALS) {
        return;
    }
    g->next = g->tick + 480 + lc_rand(r, 241);
    if (g->stock == 2) {
        return;
    }
    for (int k = 0; k < 64; k++) {
        LcXZ p = random_point(r, 13);
        if (!clear(p, .65f) || (g->stock && lc_dist(g->pickup[0].at, p) < 2)) {
            continue;
        }
        g->pickup[g->stock++] = (Pickup){p, DOUBLE + lc_rand(r, 2), g->tick + 1200};
        g->given++;
        break;
    }
}
static int closest(Match *g, LcXZ at, bool special) {
    float distance = 1;
    int pick = -1;
    for (int i = 0; i < g->n; i++) {
        Player *p = g->player + i;
        if (p->weapon || (!special && p->loaded)) {
            continue;
        }
        float d = lc_dist(position(p), at);
        if (d < distance || (pick < 0 && d == distance)) {
            pick = i;
            distance = d;
        }
    }
    return pick;
}
static void collect(Match *g, LcRound *r) {
    int n = 0;
    for (int i = 0; i < g->stock; i++) {
        if (g->pickup[i].expires > g->tick) {
            g->pickup[n++] = g->pickup[i];
        }
    }
    g->stock = n;
    spawn(g, r);
    n = 0;
    for (int i = 0; i < g->stock; i++) {
        Pickup special = g->pickup[i];
        int j = closest(g, special.at, true);
        if (j < 0) {
            g->pickup[n++] = special;
        } else {
            g->player[j].weapon = special.weapon;
        }
    }
    g->stock = n;
    n = 0;
    for (int i = 0; i < g->count; i++) {
        Dart *d = g->darts + i;
        int j = d->flying || d->ready > g->tick ? -1 : closest(g, lc_xz(d->at), false);
        if (j < 0) {
            g->darts[n++] = *d;
        } else {
            g->player[j].loaded = true;
            g->player[j].reload = g->tick + 27;
        }
    }
    g->count = n;
}
