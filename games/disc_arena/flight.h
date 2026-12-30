#pragma once
static void flash(Arena *a, const LcRound *r, LcVec p, unsigned ink, bool big) {
    a->glow[a->next++ % 24] = (struct Flash){p, lc_event_tick(r), ink, big};
}
static void score(Arena *a, LcRound *r, unsigned i, unsigned target, bool split) {
    Runner *owner = a->runner + i;
    int delta = i == target ? -2 : split ? 1 : 2;
    owner->halves += delta;
    if (i != target) {
        owner->kills++;
        owner->combo++;
        if (owner->combo > owner->bestCombo) {
            owner->bestCombo = owner->combo;
        }
        lc_highlight(r, i,
                     split                 ? "Discsplosion"
                     : owner->disc.pulling ? "Return strike"
                     : owner->roll         ? "Cartwheel throw"
                     : owner->banks        ? "Bank shot"
                                           : "Direct hit",
                     65 + 8 * owner->combo + owner->banks);
    } else {
        lc_highlight(r, i, "Return to sender", 46);
    }
    if (!i) {
        lc_sound(r, delta < 0 ? "minus" : "plus");
        a->last = 66;
        a->delta = delta;
    }
}
static bool knock_out(Arena *a, LcRound *r, unsigned victim) {
    Runner *v = a->runner + victim;
    if (v->dead || v->protect) {
        return false;
    }
    flash(a, r, middle(v), r->color[victim], true);
    lc_sound(r, "blast");
    v->dead = r->practice ? 90 : RESPAWN;
    v->guard = false;
    v->disc = (Disc){.stage = SPENT};
    v->combo = 0;
    v->charging = false;
    return true;
}
static void caught(Runner *p, unsigned i, LcRound *r) {
    p->disc = (Disc){.p = hand(p), .ink = i, .credit = i};
    p->banks = 0;
    if (!i) {
        lc_sound(r, "bank1");
    }
}
static bool can_catch(const Runner *p) {
    const Disc *d = &p->disc;
    LcVec v = lc_vsub(d->p, p->p);
    return d->age > 12 && lc_length(lc_xz(v)) <= .7f && v.y >= -disc_radius && v.y <= 1.8f + disc_radius &&
           (d->pulling || !d->hazard || d->stage == REST || lc_vlength(d->v) < 8 || p->protect);
}
static void launch(Runner *p, LcRound *r, unsigned i, Intent in) {
    Disc *d = &p->disc;
    d->p = hand(p);
    if (!p->committed || p->shield || p->flip > 6) {
        return;
    }
    p->committed = false;
    LcVec origin = lc_vadd(p->p, (LcVec){0, 1.14f, 0}),
          offset = lc_vadd(lc_vmul(aim(p), .54f), lc_xyz(lc_mul(right_of(p->yaw), .21f), 0));
    Contact hit = cast(origin, offset, disc_radius);
    LcVec release = along(origin, offset, lc_clamp(hit.t - .02f, 0, 1));
    // The runner needs more clearance from the perimeter than the disc does.
    for (unsigned k = 0; k < STEPS; k++) {
        Block b = blocks[k];
        if (release.y - disc_radius < b.height && touches(b, lc_xz(release), disc_radius - .0001f)) {
            p->charge = 0;
            return;
        }
    }
    *d = (Disc){.stage = AIR,
                .p = release,
                .previous = release,
                .v = lc_vmul(aim(p), lc_ion_launch(p->charge)),
                .credit = i,
                .ink = i,
                .locked = in.pull,
                .budget = -1};
    p->thrown = 27;
    p->charge = 0;
    p->banks = 0;
    if (!i || lc_length(lc_xz(p->p)) < 6) {
        lc_sound(r, "launch");
    }
    if (!i) {
        lc_sound(r, "spin");
    }
}
static void propel(Disc *d, LcVec pull, float dt) {
    if (d->pulling) {
        d->budget = -1;
        d->v = returning(d->v, pull, dt);
        return;
    }
    float speed = lc_vlength(d->v);
    d->budget = decay(d->budget < 0 ? speed : fminf(speed, d->budget), dt);
    float gravity = 1 - lc_smooth((d->budget - 2) / 6);
    float old = d->v.y;
    d->v = lc_vmul(lc_vunit(d->v), decay(speed, dt));
    if (old < 0) {
        d->v.y += (old - d->v.y) * gravity;
    }
    d->v.y -= 8 * gravity * dt;
}
static Contact guard_hit(const Runner *b, LcVec at, LcVec travel) {
    LcVec offset = lc_vsub(at, shield_center(b)), n = aim(b);
    float m = morph(b);
    Contact miss = {.t = 2};
    if (m > 0) {
        float width = .65f + .45f * m, ratio = (width + disc_radius) / (width * m + disc_radius);
        LcVec v = along(offset, n, lc_vdot(n, offset) * (ratio - 1)),
              w = along(travel, n, lc_vdot(n, travel) * (ratio - 1));
        if (lc_vdot(v, w) >= 0) {
            return miss;
        }
        float t = lc_cast_sphere(v, w, width + disc_radius);
        LcVec normal = along(v, w, t);
        return (Contact){t, lc_vunit(along(normal, n, lc_vdot(n, normal) * (ratio - 1)))};
    }
    float rate = lc_vdot(n, travel);
    if (rate >= -.00001f) {
        return miss;
    }
    float time = (disc_radius - lc_vdot(offset, n)) / rate;
    LcVec local = along(offset, travel, time);
    if (time < 0 || time > 1 || lc_vlength(along(local, n, -disc_radius)) > .65f + disc_radius) {
        return miss;
    }
    return (Contact){time, n};
}
enum HitType { SURFACE, PLAYER, DEFLECT, PROTECTION };
static void travel_disc(Arena *a, LcRound *r, unsigned i, Intent c) {
    Runner *p = a->runner + i;
    Disc *d = &p->disc;
    if (p->dead) {
        return;
    }
    if (d->stage == SPENT) {
        if (d->delay && !--d->delay) {
            caught(p, i, r);
        }
        return;
    }
    if (d->stage == HELD) {
        launch(p, r, i, c);
        return;
    }
    if (!c.pull) {
        d->locked = false;
    }
    d->blocked = c.pull && !d->locked && !sight(hand(p), d->p, .08f);
    d->pulling = c.pull && !d->locked && !d->blocked;
    if (can_catch(p)) {
        caught(p, i, r);
        return;
    }
    d->age++;
    d->previous = d->p;
    if (d->stage == REST) {
        if (!d->pulling) {
            return;
        }
        d->stage = AIR;
        d->v = (LcVec){0, 2, 0};
    }
    if (d->pulling) {
        d->ink = i;
    }
    propel(d, lc_vsub(hand(p), d->p), r->dt);
    LcVec v = lc_vmul(d->v, r->dt);
    bool lethal = lc_vlength(d->v) >= 8;
    Contact hit = cast(d->p, v, disc_radius);
    enum HitType kind = SURFACE;
    unsigned target = 0;
    for (unsigned j = 0; j < r->count; j++) {
        const Runner *q = a->runner + j;
        if (q->dead) {
            continue;
        }
        if (i != j && q->protect) {
            LcVec offset = lc_vsub(d->p, middle(q));
            float t = lc_cast_sphere(offset, v, 1.25f + disc_radius);
            if (t <= 1 && t <= hit.t && lc_vdot(offset, v) < 0) {
                hit = (Contact){t, lc_vunit(along(offset, v, t))};
                kind = PROTECTION;
                target = j;
            }
            continue;
        }
        if (q->guard) {
            Contact h = guard_hit(q, d->p, v);
            if (h.t <= 1 && h.t <= hit.t) {
                hit = h;
                kind = DEFLECT;
                target = j;
            }
        }
        if (!lethal || q->protect || (i == j && (!d->hazard || d->pulling))) {
            continue;
        }
        float t =
            lc_cast_cylinder(lc_vsub(d->p, q->p), v, .35f + disc_radius, -disc_radius, 1.8f + disc_radius);
        if (t < hit.t) {
            hit = (Contact){.t = t};
            kind = PLAYER;
            target = j;
        }
    }
    d->trail[d->history++ % TRAIL] = d->p;
    d->p = along(d->p, v, fminf(1, hit.t));
    if (hit.t <= 1) {
        if (kind == PLAYER) {
            unsigned credit = d->credit;
            if (knock_out(a, r, target)) {
                score(a, r, credit, target, false);
            }
            if (p->dead) {
                return;
            }
            d->v = lc_vmul(d->v, .8f);
        } else {
            LcVec n = hit.normal;
            d->p = along(d->p, n, .01f);
            d->v = lc_vreflect(d->v, n);
            if (kind == DEFLECT || kind == PROTECTION) {
                if (kind == DEFLECT) {
                    d->credit = d->ink = target;
                    d->hazard = true;
                    a->runner[target].blocks++;
                    a->runner[target].flash = 12;
                    lc_highlight(r, target, "Deflection", 50);
                }
                d->locked = d->pulling;
                d->pulling = false;
            } else {
                if (n.y < .5f || d->p.y > disc_radius + .06f) {
                    d->hazard = true;
                }
                if (d->pulling) {
                    d->v = lc_vmul(d->v, fabsf(n.y) < .5f ? 1 : .35f);
                } else if (n.y > .5f) {
                    if (d->budget > 0) {
                        d->v = lc_vmul(lc_vunit(d->v), fminf(d->budget, lc_vlength(d->v)));
                    } else {
                        d->v.y = 0;
                    }
                }
                if (fabsf(n.y) < .5f) {
                    p->banks++;
                }
            }
            if (lc_vlength(d->v) > 1) {
                static const char *const bounce[] = {"bank1", "bank2", "bank3"};
                lc_sound(r, bounce[(d->age + i) % 3]);
                flash(a, r, d->p, r->color[d->ink], false);
            }
        }
    }
    if (can_catch(p) || fabsf(d->p.x) > 19 || fabsf(d->p.z) > 19 || d->p.y < -.2f || d->p.y > 15) {
        caught(p, i, r);
        return;
    }
    if (!d->pulling && lc_vlength(d->v) < 1 &&
        d->p.y <= support(lc_xz(d->p), d->p.y) + disc_radius + .045f) {
        d->stage = REST;
        d->v = (LcVec){0};
    }
}
static void clashes(Arena *a, LcRound *r) {
    for (unsigned i = 0; i < r->count; i++) {
        Disc *one = &a->runner[i].disc;
        if (one->stage != AIR) {
            continue;
        }
        for (unsigned j = i + 1; j < r->count; j++) {
            Disc *two = &a->runner[j].disc;
            if (two->stage != AIR) {
                continue;
            }
            LcVec delta = lc_vsub(one->previous, two->previous);
            LcVec v1 = lc_vsub(one->p, one->previous), v2 = lc_vsub(two->p, two->previous);
            float t = lc_cast_sphere(delta, lc_vsub(v1, v2), 2 * disc_radius);
            if (t > 1 || lc_vdot(lc_vsub(one->v, two->v), along(delta, lc_vsub(v1, v2), t)) >= 0) {
                continue;
            }
            LcVec center = lc_vmul(lc_vadd(along(one->previous, v1, t), along(two->previous, v2, t)), .5f);
            unsigned left = one->credit, right = two->credit;
            one->stage = two->stage = SPENT;
            one->delay = two->delay = 300;
            flash(a, r, center, r->color[left], true);
            lc_sound(r, "blast");
            lc_highlight(r, left, "Discsplosion", 80);
            for (unsigned k = 0; k < r->count; k++) {
                Runner *p = a->runner + k;
                LcVec d = lc_vsub(center, p->p);
                d.y -= lc_clamp(d.y, .32f, 1.48f);
                if (lc_vlength(d) > 3.32f || !knock_out(a, r, k)) {
                    continue;
                }
                score(a, r, left, k, left != right);
                if (left != right) {
                    score(a, r, right, k, true);
                }
            }
            break;
        }
    }
}
