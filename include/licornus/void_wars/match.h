#pragma once
// Optional sector implementation. Included by game.h only for the two modes.
#include "sector.h"
#include "field.h"
#include "weapons.h"

static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind_movement(b);
    lc_bind(b, "fire", FIRE, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(b, "beam", BEAM, LC_KEY_MOUSE_RIGHT, 0);
    lc_bind(b, "watch", AIM_UP, LC_KEY_TAB, 0);
    lc_bind(b, "home", HOME, 'T', 0);
    lc_bind(b, "buy", BUY, 'E', 0);
    lc_bind(b, "bomb", BOMB, 'Q', 0);
    lc_bind(b, "deflect", PULSE, LC_KEY_SPACE, 0);
}
static void start_sector(Sector *g, LcRound *r, unsigned teams, bool friendly) {
    *g = (Sector){.n = r->count, .rush = 1680, .teamMode = teams > 0, .friendly = teams && friendly};
    g->ring = 28 / sinf(LC_PI / g->n);
    g->radius = g->ring + 14;
    g->slots = 2 + (g->n <= 6 ? 2 : (g->n + 2) / 3);
    int slot[LC_PLAYERS];
    if (teams) {
        g->sides = lc_teams(&g->teams, r, teams);
        for (int j = 0; j < g->sides; ++j) {
            slot[j] = j;
        }
    } else {
        // Preserve free-for-all replay seeds and base order.
        g->sides = g->n;
        for (int i = 0; i < g->n; i++) {
            int j = lc_rand(r, i + 1);
            slot[i] = i;
            if (i != j) {
                slot[i] = slot[j];
                slot[j] = i;
            }
            g->teams.side[i] = i;
            g->teams.size[i] = 1;
            g->teams.members[i] = 1u << i;
        }
    }
    for (int j = 0; j < g->sides; ++j) {
        LcXZ n = unit(LC_PI * .5f + slot[j] * 2 * LC_PI / g->sides), p = lc_mul(n, g->ring);
        int hp = 30 * g->teams.size[j];
        Base *b = &g->base[j];
        *b = (Base){.at = p, .hp = hp, .maximum = hp, .target = -1, .heal = 300, .owner = -1};
        for (int i = 0; i < g->n; i++) {
            if (side(g, i) != j) {
                continue;
            }
            if (b->owner < 0) {
                b->owner = i;
            }
            g->pilot[i] = (Pilot){.p = p, .aim = lc_mul(n, -1), .hp = 3};
        }
    }
    if (r->practice) {
        Pilot *p = g->pilot;
        g->base[side(g, 0)].cash = 100;
        p->p = (LcXZ){0, -5};
        p->aim = (LcXZ){0, 1};
    }
    g->camera = g->pilot->p;
    for (int j = 0; j < 8 + 4 * g->n; j++) {
        spawn_rock(g, r, 1 + lc_rand(r, 3), -1);
    }
    for (int k = 0; k < g->slots; k++) {
        if (!spawn_rock(g, r, 3, k)) {
            g->nextGold[k] = 60;
        }
    }
}
static LcXZ pointer(const Sector *g, LcPointer p) {
    return lc_add(g->camera, lc_mul((LcXZ){(p.x - .5f) * 1280, (.5f - p.y) * 720}, halfView / 360));
}
static bool on_hud(const Sector *g, LcPointer p) {
    float y = g->t < g->until ? 375 : 480;
    if (g->teamMode && lc_over(p, 991, 19, 122, 88)) {
        return true;
    }
    return lc_over(p, 1050, y, 230, 230) ||
           (g->teamMode ? lc_over(p, 760, y + 95, 290, 135) : lc_over(p, 845, y + 130, 205, 100));
}
static Order human(const Sector *g, const LcRound *r) {
    const Pilot *p = g->pilot;
    Order c = {
        .thrust = {!!(r->held & RIGHT) - !!(r->held & LEFT), !!(r->held & BOOST) - !!(r->held & GUARD)},
        .act = r->pressed,
        .aim = p->aim};
    if (r->pointer.inside && !on_hud(g, r->pointer)) {
        c.cursor = pointer(g, r->pointer);
        LcXZ d = lc_sub(c.cursor, p->p);
        if (squared(d) > .001f) {
            c.aim = lc_direction(d);
        }
        c.fire = r->held & FIRE;
    } else {
        c.act &= ~(BEAM | BOMB);
    }
    return c;
}
// Bots submit the same controls as the player. Brake near a target, mine en route
// and change course when their home station calls for help.
static Order autopilot(const Sector *g, int i) {
    const Pilot *p = g->pilot + i;
    const Base *home = &g->base[side(g, i)];
    Order c = {.aim = p->aim};
    float best = 1.e6f;
    LcXZ goal = {0}, v = {0};
    bool raid = false;
    for (int k = 0; k < g->n; k++) {
        if (enemies(g, k, i)) {
            const Pilot *q = g->pilot + k;
            const Base *target = &g->base[side(g, k)];
            if (target->owner == k && target->hp) {
                float d = lc_dist(target->at, p->p) * .88f;
                if (d < best) {
                    best = d;
                    goal = target->at;
                    raid = true;
                    v = (LcXZ){0};
                }
            }
            if (q->hp) {
                float d = lc_dist(q->p, p->p);
                if (d < best) {
                    best = d;
                    goal = q->p;
                    raid = false;
                    v = q->v;
                }
            }
        }
    }
    LcXZ delta = lc_sub(goal, p->p), direction = lc_direction(delta);
    float range = lc_length(delta);
    c.aim = lc_rotate(lead(delta, v, 60, .8f), -.036f * sinf(g->t * .032f + i));
    c.cursor = goal;
    c.fire = range < 48;
    if (p->lasers && range < 42) {
        c.act |= BEAM;
    }
    if (p->charges && range > 22 && range < 34 && !raid) {
        c.act |= BOMB;
    }
    LcXZ drive = advance(delta, direction, raid ? -20 : -12);
    drive = advance(drive, (LcXZ){-direction.z, direction.x}, 9 * sinf(g->t * .022f + i));
    if (home->cash >= 25 && (!p->lasers || !home->hp) && lc_length(p->p) < 40) {
        int k = !home->hp && home->cash >= 40 ? 0 : 1;
        drive = lc_sub(docks[k], p->p);
        if (station(p->p) == k) {
            c.act |= BUY;
        }
    } else {
        float near = 8;
        for (int j = 0; j < g->drops; j++) {
            LcXZ d = lc_sub(g->drop[j].p, p->p);
            if (lc_length(d) < near) {
                near = lc_length(d);
                drive = d;
            }
        }
        if (near == 8) {
            for (int j = 0; j < g->coins; j++) {
                LcXZ d = lc_sub(g->coin[j].p, p->p);
                if ((g->coin[j].exclude < 0 || enemies(g, g->coin[j].exclude, i)) &&
                    lc_length(d) < near * .7f) {
                    near = lc_length(d);
                    drive = d;
                }
            }
        }
    }
    LcXZ avoid = {0};
    for (int j = 0; j < g->rocks; j++) {
        Rock b = g->rock[j];
        LcXZ d = lc_sub(b.p, p->p);
        float dist = lc_length(d);
        float gap = lc_length(advance(d, lc_sub(b.v, p->v), .32f)) - radius(b);
        if (gap < 2.4f) {
            avoid = advance(avoid, lc_direction(d), -18 * (2.4f - gap));
        }
        if (dist < range && dist < 18 &&
            ((!c.fire && b.slot >= 0) || dist < radius(b) + 4 || lc_dot(direction, d) > dist * .985f)) {
            c.aim = lead(d, b.v, 60, .8f);
            c.fire = true;
            range = dist;
        }
    }
    if (g->t >= p->waveAt) {
        for (int j = 0; j < g->bolts; j++) {
            Bolt b = g->bolt[j];
            LcXZ d = lc_sub(b.p, p->p);
            if (b.owner != i && can_hit(g, b.owner, i) && squared(d) < 70 &&
                lc_sweep(d, lc_mul(lc_sub(b.v, p->v), .3f), NULL) < 1.4f) {
                c.act |= PULSE;
            }
        }
    }
    if (home->alarm > g->t && lc_dist(home->at, p->p) > 36 && home->hp * 3 < home->maximum * 2) {
        c.act |= HOME;
    }
    c.thrust = lc_sub(lc_add(lc_limit(lc_mul(drive, 1.8f), 17), avoid), p->v);
    return c;
}
static void pilot_tick(Sector *g, LcRound *r, int i, Order c) {
    Pilot *p = g->pilot + i;
    if (!p->hp) {
        return;
    }
    abilities(g, r, i, c);
    p->aim = c.aim;
    // The swept volume and the visible emitter share the live ship axis.
    if (p->beamEnd > g->t) {
        p->beam = p->aim;
    }
    if (!i && squared(c.thrust) > 0 && !squared(p->thrust)) {
        lc_sound(r, "thrust");
    }
    p->thrust = lc_limit(c.thrust, 1);
    p->v = lc_limit(
        advance(lc_mul(p->v, expf(-.2f * r->dt)), p->thrust, 30 * r->dt * (g->t < p->boostEnd ? 1.75f : 1)),
        20);
    p->p = advance(p->p, p->v, r->dt);
    if (lc_length(p->p) > g->radius - .55f) {
        LcXZ d = lc_direction(p->p);
        p->p = lc_mul(d, g->radius - .55f);
        p->v = advance(p->v, d, -fmaxf(0, lc_dot(d, p->v)));
    }
    if (c.fire) {
        fire(g, r, i);
    }
}
static void survival(Sector *g, LcRound *r, int i) {
    Pilot *p = g->pilot + i;
    Base *home = &g->base[side(g, i)];
    if (home->owner == i && !g->surge && home->hp && home->hp < home->maximum && g->t >= home->heal) {
        home->hp++;
        home->heal = g->t + 300;
    }
    for (int j = 0; p->hp && j < g->rocks; j++) {
        Rock b = g->rock[j];
        float rad = radius(b) + .55f;
        LcXZ d = lc_sub(p->p, b.p);
        if (squared(d) >= rad * rad) {
            continue;
        }
        LcXZ n = squared(d) < .001f ? (LcXZ){0, 1} : lc_direction(d);
        p->p = advance(b.p, n, rad);
        p->v = lc_limit(advance(b.v, lc_reflect(lc_sub(p->v, b.v), n), .6f), 20);
        if (p->bump <= g->t) {
            p->bump = g->t + 60;
            hurt(g, r, i, -1, 1);
        }
    }
    if (!p->hp && home->hp && p->rebirth && g->t >= p->rebirth) {
        p->hp = 3;
        p->p = home->at;
        p->v = (LcXZ){0};
        p->rebirth = 0;
        p->immune = g->t + 60;
        burst(g, p->p, 2, r->color[i]);
        hear(g, r, p->p, "back");
    }
    p->p = lc_limit(p->p, g->radius - .55f);
}
typedef struct {
    int bases, damage, hp, out;
    bool alive;
} Standing;
static int compare_team(Standing a, Standing b) {
    if (a.bases != b.bases) {
        return a.bases - b.bases;
    }
    if (a.damage != b.damage) {
        return a.damage - b.damage;
    }
    return a.hp - b.hp;
}
static void resolve(Sector *g, LcRound *r) {
    Standing score[LC_PLAYERS] = {0};
    int remaining = 0;
    for (int i = 0; i < g->n; ++i) {
        const Pilot *p = &g->pilot[i];
        int t = side(g, i);
        Standing *s = score + t;
        if (!s->alive && !p->eliminated) {
            s->alive = true;
            remaining++;
        }
        if (p->eliminated > s->out) {
            s->out = p->eliminated;
        }
        s->bases += p->bases;
        s->damage += p->damage;
        s->hp = g->base[t].hp;
    }
    if (remaining > 1 && g->t < END) {
        return;
    }
    int best = -1, draws = 0;
    for (int j = 0; j < g->sides; j++) {
        if (!score[j].alive && (remaining || score[j].out != g->t)) {
            continue;
        }
        int cmp = best < 0 ? 1 : compare_team(score[j], score[best]);
        if (cmp > 0) {
            best = j;
            draws = 1;
        } else if (!cmp && !lc_rand(r, ++draws)) {
            best = j;
        }
    }
    for (int i = 0; i < g->n; ++i) {
        const Pilot *p = &g->pilot[i];
        lc_points(r, i, p->bases);
        if (p->bases >= 2 || p->frags >= 4) {
            lc_badge(r, i);
        }
        if (g->teamMode) {
            int t = side(g, i);
            lc_place(r, i, t == best ? 1 : 2);
            lc_stat(r, i, 0, "Team", "T%d", t + 1);
            lc_stat(r, i, 1, "Bases", "%d", score[t].bases);
            lc_stat(r, i, 2, "Damage", "%d", score[t].damage);
            lc_stat(r, i, 3, "HP", "%d", score[t].hp);
        }
    }
    if (best >= 0) {
        lc_highlight(r, g->base[best].owner, "Sector secured", 40);
        if (g->teamMode) {
            lc_share_win(r, g->teams.members[best]);
        } else {
            lc_win(r, best);
        }
    }
}
static void step(void *data, LcRound *r) {
    Sector *g = data;
    g->t = r->tick + 1;
    if (g->t == 1) {
        radio_call(g, r, 0, READY);
    }
    chaos(g, r);
    pickups(g, r);
    fields(g, r);
    for (int k = 0; k < g->n; k++) {
        int i = (g->t + k) % g->n;
        Pilot *p = g->pilot + i;
        if (!p->hp) {
            continue;
        }
        Order c = i ? (r->practice ? (Order){.aim = p->aim} : autopilot(g, i)) : human(g, r);
        pilot_tick(g, r, i, c);
    }
    drift(g, r);
    int keep = 0;
    for (int j = 0; j < g->bolts; j++) {
        Bolt b = g->bolt[j];
        if (flight(g, r, &b)) {
            g->bolt[keep++] = b;
        }
    }
    g->bolts = keep;
    for (int i = 0; i < g->n; i++) {
        lasers(g, r, i);
    }
    for (int i = 0; i < g->n; i++) {
        survival(g, r, i);
    }
    for (int i = 0; i < g->sides; i++) {
        retaliate(g, r, i);
    }
    collect(g, r);
    replenish(g, r);
    if (!r->practice) {
        resolve(g, r);
    }
    if (g->pilot[g->watch].eliminated || (g->pilot[0].eliminated && (r->pressed & AIM_UP))) {
        for (int k = 1; k <= g->n; k++) {
            int i = (g->watch + k) % g->n;
            if (g->pilot[i].hp) {
                g->watch = i;
                break;
            }
        }
    }
    Pilot *p = g->pilot + g->watch;
    LcXZ at = p->hp ? p->p : g->base[side(g, g->watch)].at;
    g->camera = lc_dist(at, g->camera) > 15 ? at : advance(at, lc_sub(g->camera, at), expf(-12 * r->dt));
}
#include "view.h"
