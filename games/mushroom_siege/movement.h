#pragma once
static void die(Siege *g, LcRound *r, Actor *a, int killer) {
    if (a->dead) {
        return;
    }
    remove_actor(g, a);
    Player *p = g->player + a->owner;
    p->deaths++;
    p->respawn = g->tick + 72;
    if (!a->owner) {
        lc_sound(r, "defeat");
    }
    if (killer < 0 || killer >= g->n || g->player[killer].hero >= 0) {
        return;
    }
    if (++g->player[killer].kills >= 2) {
        lc_badge(r, killer);
    }
    lc_highlight(r, killer, "Ambush", 67);
    for (int i = 0; i < g->n; i++) {
        if (g->player[i].hero < 0) {
            g->player[i].coins = fminf(999, g->player[i].coins + 5);
        }
    }
}
static void hurt(Siege *g, LcRound *r, Actor *a, int owner) {
    if (a->dead || a->safe > g->tick || a->star > g->tick) {
        return;
    }
    if (a->power) {
        a->power = 0;
        a->duck = false;
        a->safe = g->tick + 90;
    } else {
        die(g, r, a, owner);
    }
}
static void strike(Siege *g, LcRound *r, Actor *a, int owner, bool lethal) {
    if (a->dead || a->active > g->tick || a->safe > g->tick || flames(a->kind) || a->kind == LAVA ||
        a->kind == CANNON || a->kind == SUN || a->kind == SLAB) {
        return;
    }
    a->safe = g->tick + 7;
    if (--a->health > 0 && !lethal) {
        return;
    }
    remove_actor(g, a);
    if (owner >= 0) {
        if (++g->player[owner].kills >= 2) {
            lc_badge(r, owner);
        }
        lc_highlight(r, owner, a->kind == BOSS ? "Boss defeated" : "Cleared the path",
                     a->kind == BOSS ? 96 : 55);
    }
}
static void bump(Siege *g, LcRound *r, Actor *a, int x, int y) {
    if (x < 0 || x >= g->width || y < 0 || y >= HEIGHT) {
        return;
    }
    int t = tile(g, x, y);
    if (t == BONUS) {
        g->player[a->owner].coins++;
        g->tiles[y][x] = USED;
    } else if (t == POWER || t == ITEM || t == SECRET || t == HIDDEN) {
        int kind = t == SECRET || t == HIDDEN ? STAR : a->power ? FLOWER : MUSHROOM;
        Actor *item = add(g, kind, -1, (Point){x + .5f, y + 1});
        if (!item) {
            return;
        }
        item->face = a->face;
        item->active = g->tick + 15;
        g->tiles[y][x] = USED;
    } else if (t == BRICK && a->power) {
        g->tiles[y][x] = EMPTY;
    } else {
        return;
    }
    for (int i = 0; i < g->count; i++) {
        Actor *b = g->actors + i;
        if (!hero(b->kind) && (enemy(b->kind) || b->kind >= FIRE) && fabsf(b->p.y - y - 1) < .15f &&
            fabsf(b->p.x - x - .5f) < 1) {
            strike(g, r, b, a->owner, true);
        }
    }
}
// Resolve the horizontal axis first in substeps of at most one fifth of a tile.
// A null round runs the identical movement query without mutating blocks.
static void move(Siege *g, LcRound *r, Actor *a) {
    int steps = fmaxf(1, ceilf(fmaxf(fabsf(a->v.x), fabsf(a->v.y)) / 12));
    float dx = a->v.x / (60 * steps), dy = a->v.y / (60 * steps);
    Point s = body(a);
    a->ground = false;
    for (int k = 0; k < steps; k++) {
        if (dx) {
            Point p = {a->p.x + dx, a->p.y};
            if (clear(g, p, s)) {
                a->p = p;
            } else {
                float h = copysignf(s.x * .5f, dx);
                a->p.x = (dx > 0 ? ceilf(a->p.x + h - .001f) : floorf(a->p.x + h + .001f)) - h;
                a->v.x = dx = 0;
            }
        }
        if (!dy) {
            continue;
        }
        Point p = {a->p.x, a->p.y + dy};
        int left = floorf(p.x - .5f * s.x + .001f), right = floorf(p.x + .5f * s.x - .001f),
            row = floorf(p.y + s.y);
        bool hidden = false;
        if (dy > 0 && hero(a->kind)) {
            for (int x = left; x <= right; x++) {
                if (tile(g, x, row) == HIDDEN) {
                    hidden = true;
                }
            }
        }
        if (!hidden && clear(g, p, s)) {
            a->p = p;
            continue;
        }
        if (dy > 0) {
            if (hero(a->kind) && r) {
                for (int x = left; x <= right; x++) {
                    if (solid(g, x, row) || tile(g, x, row) == HIDDEN) {
                        bump(g, r, a, x, row);
                    }
                }
            }
            a->p.y = ceilf(a->p.y + s.y - .001f) - s.y;
        } else {
            a->p.y = floorf(a->p.y + .001f);
            a->ground = true;
        }
        a->v.y = dy = 0;
    }
    if (!a->ground && a->v.y <= 0) {
        a->ground = !clear(g, (Point){a->p.x, a->p.y - .025f}, s);
    }
}
static void walk(Actor *a, Input in, float speed, float jump) {
    if (in.x) {
        a->face = in.x > 0 ? 1 : -1;
    }
    a->v.x = lc_approach(a->v.x, a->duck ? 0 : in.x * speed, (a->ground ? 36 : 20) / 60.f);
    a->edge = a->ground ? 5 : a->edge > 0 ? a->edge - 1 : 0;
    a->buffer = in.jump ? 6 : a->buffer > 0 ? a->buffer - 1 : 0;
    if (a->buffer && a->edge && jumpable(a->kind)) {
        a->v.y = jump;
        a->edge = a->buffer = 0;
        a->ground = false;
    }
    if (!in.hold) {
        a->v.y = fminf(5.5f, a->v.y);
    }
    a->v.y = fmaxf(-22, a->v.y - (in.hold && a->v.y > 0 ? 18 : 28) / 60.f);
}
static void run(Siege *g, LcRound *r, Actor *a, Input in) {
    a->duck = a->power && (in.duck || (a->duck && !clear(g, a->p, (Point){.72f, 1.78f})));
    walk(a, in, in.run ? 7.5f : 4.7f, 12.2f);
    move(g, r, a);
}
static void pickup(Siege *g, Actor *a) {
    if (a->kind == FLOWER || a->kind == COIN) {
        return;
    }
    a->v.x = a->face * 2.2f;
    if (a->kind == STAR && a->ground) {
        a->v.y = 8;
    }
    a->v.y = fmaxf(-20, a->v.y - 28 / 60.f);
    move(g, NULL, a);
    if (!a->v.x) {
        a->face *= -1;
    }
}
