#pragma once
static void shoot(Siege *g, Actor *a, int kind, float x, float y, float h, int life) {
    if (owned(g, -1, FIRE, EGG) >= 96) {
        return;
    }
    float offset = x ? a->face * (body(a).x * .5f + .25f) : 0;
    Actor *shot = add(g, kind, a->owner, (Point){a->p.x + offset, a->p.y + h});
    if (!shot) {
        return;
    }
    shot->v = (Point){x, y};
    shot->face = a->face;
    shot->expires = g->tick + life;
    shot->phase = a->kind == LAVA;
}
static void hero_step(Siege *g, LcRound *r, Actor *a, Input in) {
    run(g, r, a, in);
    Player *p = g->player + a->owner;
    p->far = fmaxf(p->far, a->p.x);
    if (in.action && a->power == 2 && a->cool <= g->tick && owned(g, a->owner, FIRE, FIRE) < 2) {
        a->cool = g->tick + 14;
        shoot(g, a, FIRE, a->face * 10, -1, .65f, 180);
    }
    if (!g->team && a->p.x >= g->flag.x && a->p.y >= 1 && a->p.y <= g->flag.y + 10) {
        g->finish = a->owner;
        g->team = 1;
        lc_highlight(r, a->owner, "Captured the flag", 99);
    }
}
static void projectile(Siege *g, Actor *a) {
    int k = a->kind;
    if (k == FIRE || k == AXE || k == EGG || a->phase) {
        a->v.y -= 28 / 60.f;
    }
    if (k == AXE || k == BULLET || a->phase) {
        a->p.x += a->v.x / 60;
        a->p.y += a->v.y / 60;
        return;
    }
    float vx = a->v.x;
    move(g, NULL, a);
    if (a->ground && k == FIRE) {
        a->v.y = 6;
    } else if (a->ground && k == EGG) {
        if (owned(g, -1, GOOMBA, CANNON) < 72) {
            Actor *spike = add(g, SPINY, a->owner, a->p), *target = nearest(g, a->p);
            if (spike) {
                spike->face = target && target->p.x < a->p.x ? -1 : 1;
            }
        }
        remove_actor(g, a);
    } else if (a->ground || (vx && !a->v.x)) {
        remove_actor(g, a);
    }
}
static Point firebar(const Actor *a, int tick, int index) {
    float angle = (tick - a->active) * .03f + a->anchor.x * .13f, d = (index + 1) * .65f;
    return (Point){a->p.x + cosf(angle) * d, a->p.y + .45f + sinf(angle) * d};
}
static void enemy_step(Siege *g, LcRound *r, Actor *a, Input in) {
    int k = a->kind, t = g->tick;
    bool act = in.action && t >= a->cool;
    if (flames(k)) {
        return;
    }
    if (k == CANNON || k == LAVA) {
        if (t < a->cool) {
            return;
        }
        a->cool = t + interval(r, k);
        if (k == CANNON) {
            Actor *target = nearest(g, a->p);
            if (target) {
                a->face = target->p.x < a->p.x ? -1 : 1;
            }
            shoot(g, a, BULLET, a->face * 6, 0, .4f, 720);
        } else {
            shoot(g, a, FLAME, 0, 13, .1f, 180);
        }
        return;
    }
    if (k == PLANT) {
        if (act) {
            a->until = t + 39;
            a->cool = t + 75;
        }
        a->phase = a->until > t;
        return;
    }
    if (k == SLAB) {
        if (!a->phase && act) {
            a->phase = 1;
            a->v.y = -22;
        }
        if (a->phase == 1) {
            move(g, NULL, a);
            if (a->ground) {
                a->phase = 2;
                a->until = t + 27;
            }
        }
        if (a->phase == 2 && t >= a->until) {
            a->phase = 3;
        }
        if (a->phase == 3) {
            a->p.y = lc_approach(a->p.y, a->anchor.y, 4.f / 60);
            if (a->p.y >= a->anchor.y) {
                a->phase = 0;
                a->v.y = 0;
            }
        }
        return;
    }
    if (k == CLOUD) {
        a->v.x = in.x * 5;
        a->p.x = lc_clamp(a->p.x + a->v.x / 60, .7f, g->width - .7f);
        if (act && owned(g, a->owner, SPINY, SPINY) < 8 && g->count < 180) {
            a->cool = t + 84;
            shoot(g, a, EGG, 0, -2, -.3f, 360);
        }
        return;
    }
    if (k == SUN) {
        LcXZ push = lc_limit((LcXZ){in.x, in.y}, 1);
        LcXZ v = lc_add((LcXZ){a->v.x, a->v.y}, lc_mul(push, 22.f / 60));
        v = lc_limit(lc_mul(v, expf(-.65f / 60)), 13);
        a->p.x += v.x / 60;
        a->p.y += v.z / 60;
        if (a->p.x < .9f || a->p.x > g->width - .9f) {
            v.x *= -.4f;
        }
        if (a->p.y < 2 || a->p.y > HEIGHT + 2) {
            v.z *= -.4f;
        }
        a->v = (Point){v.x, v.z};
        a->p.x = lc_clamp(a->p.x, .9f, g->width - .9f);
        a->p.y = lc_clamp(a->p.y, 2, HEIGHT + 2);
        return;
    }
    bool patrol = !controlled(g, a);
    if (patrol) {
        in = (Input){.x = a->face};
    }
    float speed = k == POKEY ? 1.6f : k == SPINY ? 2.8f : k == BOSS ? 3 : 4;
    walk(a, in, speed, k == BOSS ? 11 : 10.8f);
    move(g, NULL, a);
    if (patrol && !a->v.x) {
        a->face *= -1;
    }
    if (act && k == BOSS) {
        a->cool = t + 51;
        shoot(g, a, FLAME, a->face * 7, 0, 1.1f, 240);
    }
    if (act && k == HAMMER) {
        a->cool = t + 180;
        a->burst = 3;
        a->until = t;
    }
    if (a->burst && t >= a->until) {
        a->burst--;
        a->until = t + 10;
        shoot(g, a, AXE, a->face * (4 + a->burst * .5f), 10, 1.2f, 180);
    }
}
static void contacts(Siege *g, LcRound *r) {
    for (int i = 0; i < g->count; i++) {
        Actor *a = g->actors + i;
        if (a->dead || !hero(a->kind)) {
            continue;
        }
        Point s = body(a);
        for (int x = floorf(a->p.x - s.x * .5f); x <= floorf(a->p.x + s.x * .5f); x++) {
            for (int y = floorf(a->p.y); y <= floorf(a->p.y + s.y); y++) {
                if (tile(g, x, y) == GOLD) {
                    g->tiles[y][x] = EMPTY;
                    g->player[a->owner].coins++;
                }
            }
        }
        for (int j = 0; j < g->count && !a->dead; j++) {
            Actor *b = g->actors + j;
            int k = b->kind;
            if (b->dead || b->active > g->tick || hero(k) || k == FIRE) {
                continue;
            }
            if (flames(k)) {
                for (int f = 0; f < flames(k); f++) {
                    Point p = firebar(b, g->tick, f);
                    p.y -= .25f;
                    if (overlap(a->p, s, p, (Point){.5f, .5f})) {
                        hurt(g, r, a, b->owner);
                    }
                }
                continue;
            }
            if (!overlap(a->p, s, b->p, body(b))) {
                continue;
            }
            if (k >= MUSHROOM && k <= COIN) {
                if (k == STAR) {
                    a->star = g->tick + 480;
                } else if (k == COIN) {
                    g->player[a->owner].coins++;
                } else if (!a->power || k == FLOWER) {
                    a->power = k == FLOWER ? 2 : 1;
                }
                if (!clear(g, a->p, body(a))) {
                    a->duck = true;
                }
                remove_actor(g, b);
                continue;
            }
            if ((k == PLANT && !b->phase) || k == LAVA) {
                continue;
            }
            if (a->star > g->tick) {
                strike(g, r, b, a->owner, true);
                continue;
            }
            float top = b->p.y + body(b).y;
            bool stomp = a->v.y < -.1f && a->p.y >= top - .38f;
            if (stomp && (k == GOOMBA || k == HAMMER || k == CLOUD || k == BULLET)) {
                if (k == BULLET) {
                    remove_actor(g, b);
                } else {
                    strike(g, r, b, a->owner, true);
                    a->p.y = top;
                }
                a->v.y = 9;
            } else {
                hurt(g, r, a, b->owner);
                if (k >= FIRE) {
                    remove_actor(g, b);
                }
            }
        }
    }
    for (int i = 0; i < g->count; i++) {
        Actor *a = g->actors + i;
        if (a->kind != FIRE || a->dead) {
            continue;
        }
        for (int j = 0; j < g->count; j++) {
            Actor *b = g->actors + j;
            if (b->dead || b->active > g->tick || !enemy(b->kind) ||
                !overlap(a->p, body(a), b->p, body(b))) {
                continue;
            }
            strike(g, r, b, a->owner, false);
            remove_actor(g, a);
            break;
        }
    }
}
