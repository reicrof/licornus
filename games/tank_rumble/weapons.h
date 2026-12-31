#pragma once
static void damage(Match *g, LcRound *r, int owner, int target, int amount, bool critical) {
    Tank *p = g->p + target, *killer = g->p + owner;
    if (!p->hp || p->protect > g->tick) {
        return;
    }
    if (p->shield) {
        int taken = amount < p->shield ? amount : p->shield;
        p->shield -= taken;
        amount -= taken;
        cue(r, "shieldhit", p->pos);
        impact(g, p->pos, 1.6f, LC_SPARK, 0x6cfaff);
    }
    if (amount <= 0) {
        return;
    }
    p->hp -= amount;
    p->pain = g->tick + 9;
    if (p->hp > 0) {
        if (critical) {
            cue(r, "armorhit", p->pos);
        }
        return;
    }
    p->hp = p->shield = p->turbo = p->held = p->charges = 0;
    p->chosen = false;
    p->speed = 0;
    p->deaths++;
    p->streak = 0;
    p->respawn = g->tick + 180;
    if (owner == target) {
        p->score--;
    } else {
        killer->score++;
        killer->kills++;
        if (killer->hp && ++killer->streak == 3) {
            lc_badge(r, owner);
        }
        lc_highlight(r, owner, "Tank destroyed", 60 + (int)fminf(34, lc_dist(p->pos, killer->pos) * .5f));
    }
    lc_points(r, owner, killer->score);
    g->wreck[g->next++ % WRECKS] = (Wreck){p->pos, p->kind, g->tick, p->heading};
    impact(g, p->pos, 1, LC_BLAST, 0xff8d24);
    cue(r, lc_dist(p->pos, g->p->pos) > 35 ? "far" : "blast", p->pos);
}
static void splash(Match *g, LcRound *r, int owner, V at, int amount, float radius, int skip) {
    for (int i = 0; i < g->n; i++) {
        Tank *p = g->p + i;
        if (i == skip || !p->hp) {
            continue;
        }
        float d = lc_dist(p->pos, at), reach = spec[p->kind].radius;
        if (d > radius + reach) {
            continue;
        }
        float t = trace(g, at, p->pos, 0, NULL);
        if (t < .98f && d * (1 - t) > reach) {
            continue;
        }
        damage(g, r, owner, i, amount, true);
    }
}
static int lock_on(const Match *g, int owner, V pos, float yaw) {
    float reach = 80;
    int slot = -1;
    for (int j = 0; j < g->n; j++) {
        if (j == owner || !g->p[j].hp) {
            continue;
        }
        V v = lc_sub(g->p[j].pos, pos);
        float d = lc_length(v);
        if (d > .001f && d < reach && lc_dot(v, lc_forward(yaw)) >= cosf(35 * rad) * d) {
            slot = j;
            reach = d;
        }
    }
    return slot;
}
static bool shoot(Match *g, LcRound *r, int i, bool missile) {
    Tank *p = g->p + i;
    const Spec *s = spec + p->kind;
    if (g->shots == SHOTS || (!missile && g->tick < p->ready)) {
        return false;
    }
    V muzzle = offset(p->pos, p->gun, s->muzzle);
    float clip = trace(g, p->pos, muzzle, 0, NULL);
    if (clip < 1) {
        muzzle = offset(p->pos, p->gun, s->muzzle * fmaxf(0, clip - .02f));
    }
    float a = p->gun;
    if (!missile && s->spread) {
        a += rad * s->spread * (lc_rand(r, 65536) / 32768.f - 1);
    }
    float speed = missile ? 28 : s->speed;
    int lifespan = missile ? 192 : (int)ceilf(60 * s->range / speed);
    g->shot[g->shots++] = (Shot){muzzle,  lc_mul(lc_forward(a), speed * dt),       i,
                                 p->kind, missile ? lock_on(g, i, p->pos, a) : -1, g->tick + lifespan,
                                 missile};
    p->protect = 0;
    p->flash = g->tick + 5;
    if (!missile) {
        p->ready = g->tick + (int)ceilf(s->period * 60);
    }
    const char *sounds[] = {"light", "medium", "heavy"};
    cue(r, missile ? "missilelaunch" : sounds[p->kind], muzzle);
    impact(g, muzzle, s->barrel, LC_SPARK, 0xffb52f);
    return true;
}
static void power(Match *g, LcRound *r, int i) {
    Tank *p = g->p + i;
    if (!p->hp || !p->charges) {
        return;
    }
    switch (p->held) {
    case MINE: {
        if (g->mines >= MINES) {
            return;
        }
        V at = offset(p->pos, p->heading, -spec[p->kind].radius - 1.2f);
        resolve(g, &at, .4f);
        g->mine[g->mines++] = (Mine){at, i, g->tick + 48, g->tick + 3600, false};
        cue(r, "mineplace", at);
        break;
    }
    case MISSILE:
        if (!shoot(g, r, i, true)) {
            return;
        }
        break;
    case SHIELD:
        p->shield = 30;
        p->shieldEnd = g->tick + 600;
        cue(r, "shieldon", p->pos);
        break;
    case TURBO:
        p->turbo = g->tick + 300;
        cue(r, "turbo", p->pos);
        break;
    default:
        return;
    }
    if (!--p->charges) {
        p->held = EMPTY;
    }
}
static void projectiles(Match *g, LcRound *r) {
    for (int k = 0; k < g->shots;) {
        Shot *b = g->shot + k;
        if (b->missile) {
            float yaw = lc_bearing(b->delta);
            if (b->target < 0 || !g->p[b->target].hp) {
                b->target = lock_on(g, b->owner, b->pos, yaw);
            }
            if (b->target >= 0) {
                float desired = lc_bearing(lc_sub(g->p[b->target].pos, b->pos));
                b->delta = lc_mul(lc_forward(lc_turn_toward(yaw, desired, rad * 200 * dt)), 28 * dt);
            }
        }
        V end = lc_add(b->pos, b->delta);
        int victim = -1, wall;
        float best = trace(g, b->pos, end, 0, &wall);
        for (int j = 0; j < g->n; j++) {
            const Tank *q = g->p + j;
            if (!q->hp || b->owner == j) {
                continue;
            }
            float t = lc_cast_sphere(lc_xyz(lc_sub(b->pos, q->pos), 0), lc_xyz(b->delta, 0),
                                     spec[q->kind].radius);
            if (t < best) {
                best = t;
                victim = j;
                wall = -1;
            }
        }
        if (best >= 1 && b->expires > g->tick) {
            b->pos = end;
            k++;
            continue;
        }
        V at = lc_add(b->pos, lc_mul(b->delta, best - .05f / lc_length(b->delta)));
        const Spec *s = spec + b->gun;
        bool bullet = !b->missile && b->gun == JEEP;
        int amount = b->missile ? 20 : (int)s->damage;
        if (victim >= 0) {
            damage(g, r, b->owner, victim, amount, !bullet);
        }
        if (bullet) {
            if (best < 1) {
                impact(g, at, 1.4f, LC_SPARK, 0xfcd469);
                cue(r, "bulletimpact", at);
            }
        } else {
            if (wall >= 0) {
                g->wall[wall] -= amount + (b->missile ? 0 : (int)s->splash);
                if (g->wall[wall] <= 0) {
                    g->wall[wall] = 0;
                    impact(g, cover[SOLID + wall].center, 1.3f, LC_DUST, 0x975c30);
                    cue(r, "wallbreak", at);
                }
            }
            if (!b->missile && s->splash) {
                splash(g, r, b->owner, at, s->splash, s->blast, victim);
            }
            impact(g, at, .94f, LC_BLAST, 0xff9944);
        }
        *b = g->shot[--g->shots];
    }
}
static void supplies(Match *g, LcRound *r) {
    for (int k = 0; k < g->mines;) {
        Mine *m = g->mine + k;
        if (g->tick >= m->expires) {
            *m = g->mine[--g->mines];
            continue;
        }
        bool explode = false;
        if (g->tick >= m->armed) {
            for (int j = 0; j < g->n; j++) {
                const Tank *p = g->p + j;
                if (!p->hp) {
                    continue;
                }
                bool inside = lc_dist(m->pos, p->pos) <= 2.2f + .5f * spec[p->kind].radius;
                if (j == m->owner && !m->clear) {
                    m->clear = !inside;
                } else if (inside) {
                    explode = true;
                    break;
                }
            }
        }
        if (!explode) {
            k++;
            continue;
        }
        splash(g, r, m->owner, m->pos, 30, 4, -1);
        impact(g, m->pos, .4f, LC_BLAST, 0xff8a29);
        cue(r, "blast", m->pos);
        *m = g->mine[--g->mines];
    }
    for (int k = 0; k < 8; k++) {
        Pad *pad = g->pad + k;
        if (!pad->kind) {
            if (g->tick >= pad->refill) {
                pad->kind = 1 + lc_rand(r, 5);
            }
            continue;
        }
        for (int j = 0; j < g->n; j++) {
            Tank *p = g->p + j;
            if (!p->hp || lc_dist(pads[k], p->pos) > 2.4f + spec[p->kind].radius * .5f) {
                continue;
            }
            if (pad->kind == REPAIR) {
                if (p->hp >= spec[p->kind].hp) {
                    continue;
                }
                p->hp = spec[p->kind].hp;
            } else {
                if (p->held) {
                    continue;
                }
                p->held = pad->kind;
                p->charges = (p->held == MINE || p->held == MISSILE) ? 3 : 1;
            }
            if (!j) {
                lc_sound(r, "pickup");
            }
            *pad = (Pad){.refill = g->tick + 720};
            break;
        }
    }
}
