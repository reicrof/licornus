#pragma once
// The target selection timer and the rim timer advance independently. Only
// time spent in firing range counts toward climbing down into the crater.
static void spawn(Battle *g, LcRound *r) {
    if ((g->spawn -= dt) > .00001f) {
        return;
    }
    float age = g->tick * dt;
    g->spawn =
        g->practice ? 2.2f : (1.6f - 1.1f * age / 90) / (.6f + .4f * g->n) / (g->tick >= RUSH ? 1.5f : 1);
    Enemy *e = NULL;
    int count = 0;
    for (int j = 0; j < g->slots; j++) {
        if (alive(g->enemy + j)) {
            count++;
        } else if (!g->enemy[j].maxSpeed && !e) {
            e = g->enemy + j;
        }
    }
    if (!e || count >= g->cap) {
        return;
    }
    bool rush = !g->practice && age >= 30 && random_range(r, 0, 1) < .15f + .15f * (age - 30) / 60;
    bool bomb = !rush && !g->practice && age >= 60 && !lc_rand(r, 10);
    *e = (Enemy){.type = rush ? CHARGER : bomb ? BOMBER : SHOOTER, .target = -1};
    if (e->type == SHOOTER && !g->practice) {
        e->aggressive = lc_rand(r, 10) < 3;
        e->smg = age >= 30 && !lc_rand(r, 4);
    }
    e->edge = e->aggressive ? random_range(r, 1.5f, 3) : random_range(r, 4, 9);
    e->maxSpeed = ((rush ? 5.2f : 3) + random_range(r, -.4f, .4f)) * (e->aggressive ? 1.25f : 1);
    e->range = bomb ? random_range(r, 12, 18) : random_range(r, 16, 28) * (e->smg ? .65f : 1);
    if (g->practice) {
        e->range = random_range(r, 5, 7);
    }
    e->fire = bomb ? random_range(r, 1, 2.5f) : random_range(r, .8f, 3.6f);
    float a = random_range(r, 0, 2 * LC_PI);
    e->pos = wheel(a, (g->practice ? 12 : g->radius + 21) + random_range(r, 0, 3));
    e->dir = lc_direction(lc_mul(e->pos, -1));
}
static int target(const Battle *g, LcRound *r, const Enemy *e) {
    unsigned pool[CAP], n = 0;
    int near = -1;
    float best = 1e6f;
    for (int i = 0; i < g->n; i++) {
        if (!g->p[i].hp) {
            continue;
        }
        pool[n++] = i;
        if (e && e->type == CHARGER) {
            float d = lc_dist(e->pos, g->p[i].pos);
            if (d < best) {
                best = d;
                near = i;
            }
        }
    }
    return near >= 0 ? near : n ? (int)pool[lc_rand(r, n)] : -1;
}
static void attack(Battle *g, LcRound *r, Enemy *e) {
    if (e->type == CHARGER || e->target < 0 || !g->p[e->target].hp || (e->retarget -= dt) <= 0) {
        e->target = target(g, r, e);
        if (e->type != CHARGER) {
            e->retarget = random_range(r, 2.5f, 5);
        }
    }
    if (e->target < 0) {
        e->speed = 0;
        return;
    }
    Soldier *p = g->p + e->target;
    LcXZ v = lc_sub(p->pos, e->pos);
    float d = lc_length(v);
    if (d > .0001f) {
        e->dir = lc_direction(v);
    }
    bool charge = e->type == CHARGER, inside = e->assault, bomb = e->type == BOMBER;
    e->speed = 0;
    if (charge || (bomb && inside)) {
        if (d > .95f) {
            e->speed = e->maxSpeed;
        } else {
            hurt(g, r, e->target, 1);
        }
    } else if (!inside && d > e->range) {
        e->speed = e->maxSpeed;
    } else {
        if (!inside && (e->edge -= dt) <= 0) {
            e->assault = true;
        }
        if (!bomb && d > (inside ? 2.5f : e->aggressive ? 4 : 8)) {
            e->speed = inside || e->aggressive ? e->maxSpeed : .5f;
        }
        if ((e->fire -= dt) <= 0) {
            if (bomb) {
                if (g->blasts < BLASTS) {
                    float dx = random_range(r, -1, 1), dz = random_range(r, -1, 1);
                    LcXZ aim = lc_add(p->pos, lc_mul(p->velocity, .6f));
                    aim = lc_add(aim, lc_mul(lc_limit((LcXZ){dx, dz}, 1), random_range(r, 0, 1.6f)));
                    g->blast[g->blasts++] = (Blast){e->pos, aim, -1, 156, false};
                    lc_sound(r, "throw0");
                }
                e->fire = random_range(r, 3.5f, 6);
            } else {
                float spread = (2.2f + d / 15) * (e->aggressive ? 1.5f : 1) * (e->smg ? 1.4f : 1) *
                               (e->speed > 1.5f ? 2.5f
                                : e->speed > 0  ? 1.5f
                                                : 1);
                shoot(g, r, -1, e->pos, e->dir, spread, .7f, 132);
                e->flash = g->tick;
                if (lc_dist(g->p->pos, e->pos) < 24) {
                    sound(g, r, "rifleenemy", 4);
                }
                e->fire =
                    random_range(r, 1.3f, 2.8f) * (e->aggressive ? .7f : 1) * (e->smg ? .35f : 1) * 1.3f;
            }
        }
    }
    if (e->speed <= 0) {
        return;
    }
    LcXZ dir = e->dir;
    if (!inside && !charge) {
        if ((e->wander -= dt) <= 0) {
            e->angle = random_range(r, -LC_PI / 6, LC_PI / 6);
            e->wander = random_range(r, 1, 2.2f);
        }
        dir = lc_rotate(dir, e->angle);
    }
    e->pos = lc_add(e->pos, lc_mul(dir, e->speed * dt));
    if (!g->practice && !charge && !inside && lc_length(e->pos) < g->radius + 1) {
        e->pos = lc_mul(lc_direction(e->pos), g->radius + 1);
    }
}
static void enemies(Battle *g, LcRound *r) {
    spawn(g, r);
    for (int j = 0; j < g->slots; j++) {
        Enemy *e = g->enemy + j;
        if (alive(e)) {
            attack(g, r, e);
        }
        if (e->death && g->tick - e->death >= 240) {
            *e = (Enemy){0};
        }
    }
    for (int i = 0; i < g->slots; i++) {
        Enemy *a = g->enemy + i;
        if (!alive(a)) {
            continue;
        }
        for (int j = i + 1; j < g->slots; j++) {
            Enemy *b = g->enemy + j;
            if (!alive(b)) {
                continue;
            }
            LcXZ delta = lc_sub(b->pos, a->pos);
            if (lc_dot(delta, delta) >= .81f) {
                continue;
            }
            float d = lc_length(delta);
            LcXZ offset = d > .0001f ? lc_mul(delta, .5f * (.9f - d) / d) : (LcXZ){.45f, 0};
            a->pos = lc_sub(a->pos, offset);
            b->pos = lc_add(b->pos, offset);
        }
    }
}
static bool hit(Battle *g, LcRound *r, Bullet *b) {
    if (b->owner >= 0) {
        Enemy *victim = NULL;
        float first = 2;
        for (int i = 0; i < g->slots; i++) {
            Enemy *e = g->enemy + i;
            if (!alive(e)) {
                continue;
            }
            float fraction;
            if (lc_sweep(lc_sub(b->pos, e->pos), b->delta, &fraction) <= .55f && fraction < first) {
                first = fraction;
                victim = e;
            }
        }
        if (victim) {
            kill_enemy(g, r, victim, b->owner, false);
        }
        return victim != NULL;
    }
    for (int i = 0; i < g->n; i++) {
        Soldier *p = g->p + i;
        if (!p->hp) {
            continue;
        }
        float d = lc_sweep(lc_sub(b->pos, p->pos), b->delta, NULL);
        if (d <= .5f) {
            hurt(g, r, i, 1);
            return true;
        }
        if (d <= 2.5f && !(b->grazed & (1u << i))) {
            b->grazed |= 1u << i;
            p->suppression = fminf(1, p->suppression + .22f);
            if (!i) {
                sound(g, r, "whiz", 2);
            }
        }
    }
    return false;
}
static void detonate(Battle *g, LcRound *r, Blast *b) {
    lc_imprint(&g->sand, g->tick, lc_xyz(b->at, 0), 0, true);
    if (!g->sand.width) {
        lc_mark(&g->scars, g->tick, LC_SCORCH, lc_xyz(b->at, 0), 2.2f, g->tick * .345f);
    }
    float radius = b->shell ? 3.2f : b->owner < 0 ? 2.4f : 4;
    if (b->owner < 0) {
        for (int i = 0; i < g->n; i++) {
            if (lc_dist(b->at, g->p[i].pos) <= (b->shell ? 2.6f : 2.4f)) {
                hurt(g, r, i, 2);
            }
        }
    }
    for (int i = 0; i < g->slots; i++) {
        Enemy *e = g->enemy + i;
        if (alive(e) && lc_dist(b->at, e->pos) <= radius) {
            kill_enemy(g, r, e, b->owner, false);
        }
    }
    g->smoke[g->sparks++ % 24] = (Smoke){b->at, g->tick, b->shell};
    sound(g, r, b->shell ? "explosion" : "grenadeblast", 2);
}
static void projectiles(Battle *g, LcRound *r) {
    for (int i = g->shots - 1; i >= 0; i--) {
        Bullet *b = g->bullet + i;
        bool spent = hit(g, r, b);
        b->pos = lc_add(b->pos, b->delta);
        if (spent || --b->life <= 0 || lc_dot(b->pos, b->pos) > 8100) {
            *b = g->bullet[--g->shots];
        }
    }
    if (!g->practice && g->tick >= 2700 && (g->shell -= dt) <= 0) {
        g->shell = 8.f - 3 * (g->tick - 2700) / 2700.f;
        int seat = target(g, r, NULL);
        if (seat >= 0 && g->blasts < BLASTS) {
            float x = random_range(r, -5, 5), z = random_range(r, -5, 5);
            LcXZ point = lc_add(g->p[seat].pos, (LcXZ){x, z});
            g->blast[g->blasts++] = (Blast){point, point, -1, 96, true};
            lc_sound(r, "shellwhistle0");
        }
    }
    for (int i = g->blasts - 1; i >= 0; i--) {
        Blast *b = g->blast + i;
        if (!--b->time) {
            detonate(g, r, b);
            *b = g->blast[--g->blasts];
        }
    }
}
static void supplies(Battle *g, LcRound *r) {
    if (g->tick == g->cratesAt) {
        g->cratesAt = g->practice ? g->tick + 900 : g->tick == 1800 ? 3600 : -1;
        g->drops = (g->n + 1) / 2;
        float base = random_range(r, 0, 2 * LC_PI);
        for (int i = 0; i < g->drops; i++) {
            float a = base + 2 * LC_PI * i / g->drops + random_range(r, -.3f, .3f);
            float dist = random_range(r, 2, .7f * g->radius);
            g->crate[i] = (Supply){wheel(a, dist), 1 + (int)lc_rand(r, 3), 330};
        }
        lc_sound(r, "parachute0");
    }
    for (int j = g->drops - 1; j >= 0; j--) {
        Supply *c = g->crate + j;
        if (--c->time > 0) {
            continue;
        }
        if (!c->time) {
            lc_sound(r, "digdone0");
        }
        float best = 1.6f;
        int winner = -1;
        for (int i = 0; i < g->n; i++) {
            if (g->p[i].hp) {
                float d = lc_dist(c->at, g->p[i].pos);
                if (d <= best) {
                    winner = i;
                    best = d;
                }
            }
        }
        if (winner >= 0) {
            equip(g->p + winner, c->gun);
            if (!winner) {
                lc_sound(r, "gear0");
            }
        }
        if (winner >= 0 || c->time <= -479) {
            *c = g->crate[--g->drops];
        }
    }
}
