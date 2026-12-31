#pragma once
static void rank_cars(Race *g) {
    for (int i = 0; i < g->n; i++) {
        Car *p = g->car + i;
        p->rank = 1;
        for (int j = 0; j < g->n; j++) {
            Car *q = g->car + j;
            if (q->finish ? (!p->finish || q->finish < p->finish - 1.e-7)
                          : (!p->finish && q->p.z > p->p.z)) {
                p->rank++;
            }
        }
    }
}
static float swing(const Car *p, float t) {
    const Cable *c = &p->cable;
    if (!c->latched || c->other >= 0 || t >= c->latched + 90 || t < c->latched) {
        return 0;
    }
    return sinf(LC_PI * (t - c->latched) / 90);
}
static float height(const Car *p, float t) {
    const Cable *c = &p->cable;
    float s = swing(p, t), h = s > 0 ? s * 7.5f + c->from * (1 - (t - c->latched) / 90) : 0;
    if (t < p->end[JUMP] && t >= p->air) {
        float f = (t - p->air) / (p->end[JUMP] - p->air);
        h = fmaxf(h, (1 - f) * (p->jumpStart + 13 * (1 + .25f * p->chain) * f));
    }
    return h;
}
static float top(const Race *g, const Car *p, int t) {
    bool trail = p->rank > fmaxf(1, g->n * 2 / 5);
    float scale =
        1 + (t < p->end[JUMP] ? .06f * (1 + p->chain * .25f) : 0) + (t < p->end[GHOST] && trail ? .15f : 0);
    if (t < p->ice) {
        scale *= 1 + p->iceGain;
    }
    return lc_clamp(60 * scale + (t < p->fast ? p->plus : 0) - (t < p->slow ? p->minus : 0), 0, 99);
}
static void contain(Race *g, LcRound *r, int i) {
    Car *p = g->car + i;
    float c = cosf(p->yaw), s = fabsf(sinf(p->yaw));
    float limit = width(p->p.z + 2.2f * c + 1.1f * s) - 1.1f * c - 2.2f * s;
    if (fabsf(p->p.x) <= limit) {
        return;
    }
    p->p.x = copysignf(limit, p->p.x);
    if (p->p.x * p->shove > 0) {
        p->shove = 0;
    }
    if (p->p.x * p->lateral > 0) {
        p->lateral = 0;
    }
    p->wall = g->t + 18;
    if (g->t >= p->wallCue) {
        p->wallCue = g->t + 15;
        p->speed *= .9f;
        event(g, r, i, "wall", GOLD);
    }
}
static void drive(Race *g, LcRound *r, int i, float steer, bool brake) {
    Car *p = g->car + i;
    float dt = r->dt;
    int t = g->t;
    if (t < p->flip) {
        p->p.z += p->speed * dt;
        p->p.y = p->lateral = p->shove = p->yaw = 0;
    } else {
        bool sliding = t < p->ice;
        if (sliding) {
            brake = false;
            steer = 0;
        }
        float target = brake ? 0 : top(g, p, t) * (t < p->wall ? .72f : 1), old = p->speed;
        p->speed = lc_approach(old, target, (brake ? 65 : 40) * dt);
        p->lateral = lc_approach(p->lateral, steer * 13, dt * (sliding ? .4f : 55));
        p->shove = lc_approach(p->shove, 0, 7 * dt);
        const float maxTurn = 16 * LC_PI / 180;
        p->yaw = lc_clamp(atan2f(p->lateral, fmaxf(4, p->speed)), -maxTurn, maxTurn);
        float a = swing(p, t), b = swing(p, t + 1);
        p->p.x += (p->lateral + p->shove) * dt + (b * b - a * a) * p->cable.sweep;
        p->p.z += (old + p->speed) * .5f * cosf(p->yaw) * dt;
        p->p.y = height(p, t + 1);
    }
    p->spin = fmodf(p->spin + p->speed * dt * (155 * LC_PI / 180), 2 * LC_PI);
    p->speed = fminf(p->speed, top(g, p, t + 1));
    contain(g, r, i);
}
static void launch(Car *p, int t, float y, bool chain) {
    p->chain = chain ? p->chain + 1 : 0;
    p->air = t;
    p->end[JUMP] = t + 90 + (45 * p->chain + 1) / 2;
    p->jumpStart = y;
}
static void equip(Race *g, LcRound *r, int i, int power) {
    Car *p = g->car + i;
    if (power == JUMP) {
        launch(p, g->t, p->p.y, false);
    } else {
        p->end[power] = g->t + (power == GHOST ? 360 : 600);
    }
    if (power == HOOK) {
        p->tries = 2;
        p->armed++;
    }
    p->collected++;
    event(g, r, i, power == JUMP ? "jump" : power == GHOST ? "ghost" : "field", tint[power]);
}
typedef struct {
    float time;
    int i, n;
} Contact;
static void contact(Contact *h, LcRound *r, int i, float t) {
    if (t > 1) {
        return;
    }
    if (t < h->time - .000001f) {
        h->time = t;
        h->i = i;
        h->n = 1;
    } else if (fabsf(t - h->time) < .000001f && !lc_rand(r, ++h->n)) {
        h->i = i;
    }
}
static void pickups(Race *g, LcRound *r) {
    for (int k = 0; k < g->orbs; k++) {
        Orb *o = g->orb + k;
        if (o->ready > g->t) {
            continue;
        }
        if (o->ready) {
            if (!o->fixed) {
                o->kind = 1 + lc_rand(r, 5);
            }
            o->ready = 0;
        }
        Contact h = {.time = 2, .i = -1};
        for (int i = 0; i < g->n; i++) {
            Car *p = g->car + i;
            if (p->finish || g->t < p->flip || fabsf(p->p.z - o->at.z) > 5) {
                continue;
            }
            LcVec d = lc_vsub(p->previous, lc_xyz(o->at, .225f));
            float time =
                lc_cast_rounded_box(d, lc_vsub(p->p, p->previous), (LcVec){1.1f, .625f, 2.2f}, .85f);
            contact(&h, r, i, time);
        }
        if (h.i >= 0) {
            equip(g, r, h.i, o->kind);
            o->ready = g->t + 12;
        }
    }
}
static bool impact(Race *g, LcRound *r, int i, bool missile) {
    Car *p = g->car + i;
    bool field = p->end[FIELD] > g->t;
    if (field) {
        p->speed = missile ? fminf(p->speed, fmaxf(8, p->speed * .8f)) : p->speed * .8f;
        p->saves++;
    } else {
        p->speed = missile ? fminf(p->speed, fmaxf(8, p->speed * .5f)) : fmaxf(8, p->speed * .45f);
        p->flip = g->t + 60;
        p->end[JUMP] = p->chain = 0;
        p->lateral = p->shove = p->p.y = p->yaw = 0;
        if (p->cable.other < 0) {
            p->cable.latched = 0;
        }
    }
    event(g, r, i, field ? "field" : "rock", field ? tint[FIELD] : missile ? tint[MISSILE] : GOLD);
    return field;
}
static float sweep_box(LcVec p, LcVec v, LcVec half) {
    if (fabsf(p.x) <= half.x && fabsf(p.z) <= half.z && fabsf(p.y) <= half.y) {
        return 0;
    }
    return lc_cast_box(p, v, half, NULL);
}
static void hazards(Race *g, LcRound *r) {
    float path[LC_PLAYERS];
    for (int i = 0; i < g->n; i++) {
        path[i] = g->car[i].p.z;
    }
    for (int k = 0; k < g->hazards; k++) {
        Danger *d = g->hazard + k;
        if (d->gone) {
            continue;
        }
        LcVec center = lc_xyz(d->at, d->ice ? 0 : 1.625f);
        LcVec half = d->ice ? (LcVec){3.6f, .08f, 7.2f} : (LcVec){2.15f, 2.875f, 3.25f};
        Contact h = {.time = 2, .i = -1};
        for (int i = 0; i < g->n; i++) {
            Car *p = g->car + i;
            unsigned bit = 1u << i;
            if (p->finish || g->t < p->flip) {
                continue;
            }
            if (d->contact & bit) {
                if (sweep_box(lc_vsub(p->p, center), (LcVec){0}, half) > 1) {
                    d->contact &= ~bit;
                }
                continue;
            }
            if (fabsf(p->p.z - d->at.z) > 10) {
                continue;
            }
            float f = sweep_box(lc_vsub(p->previous, center), lc_vsub(p->p, p->previous), half);
            if (f > 1) {
                continue;
            }
            if (d->ice) {
                d->contact |= bit;
                p->ice = g->t + 120;
                int ahead = 0;
                float z = p->previous.z + (path[i] - p->previous.z) * f;
                for (int j = 0; j < g->n; j++) {
                    float a = g->car[j].previous.z;
                    ahead += a + (path[j] - a) * f > z + .001f;
                }
                p->iceGain = .1f + (g->n > 1 ? .2f * ahead / (g->n - 1) : 0);
                event(g, r, i, "ice", CYAN);
            } else if (p->end[GHOST] <= g->t) {
                contact(&h, r, i, f);
            }
        }
        if (h.i >= 0) {
            Car *p = g->car + h.i;
            bool field = impact(g, r, h.i, false);
            float f = h.time;
            p->p.z =
                p->previous.z + (p->p.z - p->previous.z) * f + (1 - f) * p->speed * r->dt * cosf(p->yaw);
            if (!field) {
                p->p.x = p->previous.x + (p->p.x - p->previous.x) * f;
            }
            d->gone = true;
            contain(g, r, h.i);
        }
    }
}
static bool solid(const Car *p, int t) { return !p->finish && t >= p->flip && t >= p->end[GHOST]; }
static void collisions(Race *g, LcRound *r) {
    unsigned roof[LC_PLAYERS] = {0};
    for (int i = 0; i < g->n; i++) {
        Car *p = g->car + i;
        if (!solid(p, g->t) || p->end[JUMP] <= g->t || p->p.y >= p->previous.y) {
            continue;
        }
        float first = 2;
        int seat = -1;
        for (int j = 0; j < g->n; j++) {
            Car *q = g->car + j;
            if (i == j || !solid(q, g->t)) {
                continue;
            }
            LcVec a = lc_vsub(p->previous, q->previous), b = lc_vsub(p->p, q->p);
            if (a.y <= 1.25001f || b.y > 1.25f) {
                continue;
            }
            float f = (a.y - 1.25f) / (a.y - b.y);
            if (f < first && fabsf(a.x + f * (b.x - a.x)) < 1.76f && fabsf(a.z + f * (b.z - a.z)) < 3.74f) {
                first = f;
                seat = j;
            }
        }
        if (seat < 0) {
            continue;
        }
        Car *q = g->car + seat;
        launch(p, g->t, q->previous.y + (q->p.y - q->previous.y) * first + 1.25f, true);
        p->p.y = height(p, g->t + 1 - first);
        p->bounces++;
        roof[i] |= 1u << seat;
        roof[seat] |= 1u << i;
        lc_highlight(r, i, "Roof chain", 96 + p->chain * 10);
        event(g, r, i, "bounce", GOLD);
    }
    for (int i = 0; i < g->n; i++) {
        for (int j = i + 1; j < g->n; j++) {
            Car *a = g->car + i, *b = g->car + j;
            if (!solid(a, g->t) || !solid(b, g->t) || (roof[i] & (1u << j)) ||
                fabsf(a->p.z - b->p.z) >= 4.4f || fabsf(a->p.y - b->p.y) >= 1.22f ||
                fabsf(a->p.x - b->p.x) >= 2.2f) {
                continue;
            }
            float side = b->p.x >= a->p.x ? 1 : -1;
            bool field = a->end[FIELD] > g->t;
            if (field != (b->end[FIELD] > g->t)) {
                int attacker = field ? i : j, victim = field ? j : i;
                if (g->t >= g->bash[attacker][victim]) {
                    g->car[victim].shove = 26 * side * (field ? 1 : -1);
                    g->bash[attacker][victim] = g->t + 72;
                    g->car[attacker].bashes++;
                    event(g, r, victim, "shove", PINK);
                    lc_highlight(r, attacker, "Field bash", 76);
                }
            } else if (g->t >= g->bump[i][j]) {
                a->shove = -2.8f * side;
                b->shove = 2.8f * side;
                g->bump[i][j] = g->t + 18;
                if (fabsf(a->p.z - b->p.z) > 2.2f) {
                    (a->p.z < b->p.z ? a : b)->speed *= .96f;
                }
                event(g, r, i, "bump", 0xffffff);
            }
            float d = fminf(.25f, (2.2f - fabsf(a->p.x - b->p.x)) * .5f);
            a->p.x -= side * d;
            b->p.x += side * d;
            contain(g, r, i);
            contain(g, r, j);
        }
    }
}
