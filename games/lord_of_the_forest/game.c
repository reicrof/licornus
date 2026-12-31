#include <licornus/game.h>
#include "clearing.h"
#include "commands.h"

static void message(Forest *g, const char *text) {
    snprintf(g->message, sizeof g->message, "%s", text);
    g->messageTicks = 54;
}
static void eat(Forest *g, unsigned i, Command c) {
    Bird *b = g->bird + i;
    Seed s = g->seed[c.seed];
    const char *reason = !s.present                                          ? "Gone"
                         : b->flight                                         ? "Land first"
                         : b->hp >= 5                                        ? "Full health"
                         : lc_length(c.move) > 0 || b->knock                 ? "Stay still"
                         : lc_dist(s.at, b->at) > 1.1f                       ? "Too far"
                         : !clear(g, b->at, .275f, s.at, .15f, .025f, .025f) ? "Blocked"
                                                                             : NULL;
    if (reason) {
        b->meal = 0;
        if (!i) {
            g->last = c.seed;
            message(g, reason);
        }
    } else if (!b->meal || b->food != (unsigned)c.seed) {
        b->food = (unsigned)c.seed;
        b->meal = MEAL + 1;
    }
}
static int peck(const Forest *g, unsigned count, unsigned i) {
    const Bird *b = g->bird + i;
    float range = 1.35f;
    int at = -1;
    for (unsigned j = 0; j < count; j++) {
        const Bird *other = g->bird + j;
        if (j == i || !other->hp) {
            continue;
        }
        LcXZ delta = lc_sub(other->at, b->at);
        float d = hypotf(lc_length(delta), other->y - b->y);
        if (d > range || (d > .00316f && lc_dot(b->facing, delta) < d * .64278761f) ||
            !clear(g, b->at, b->y + .275f, other->at, other->y + .275f, .025f, .025f)) {
            continue;
        }
        range = d;
        at = (int)j;
    }
    return at;
}
static void impact(Forest *g, LcRound *r, unsigned i) {
    Bird *b = g->bird + i;
    int n = 0;
    for (unsigned j = 0; j < r->count; j++) {
        Bird *v = g->bird + j;
        if (j == i || !v->hp || hypotf(lc_dist(v->at, b->impact), v->y) > 1.575f ||
            !clear(g, b->impact, .12f, v->at, v->y + .12f, .025f, .025f)) {
            continue;
        }
        LcXZ d = lc_sub(v->at, b->impact);
        if (v->meal) {
            b->interrupts++;
        }
        v->meal = 0;
        v->slam = false;
        v->knock = 12;
        v->push = lc_mul(lc_length(d) < .001f ? b->facing : lc_direction(d), 8);
        if (!j) {
            message(g, "PUSHED");
        }
        n++;
    }
    b->shoves += n;
    if (n > b->best) {
        b->best = n;
    }
    if (n) {
        lc_highlight(r, i, n >= 3 ? "Forest Quake" : "Ground slam", 50 + 13 * n);
    }
}
static int compare(const Bird *a, const Bird *b) {
    if (a->hp != b->hp) {
        return a->hp - b->hp;
    }
    if (a->damage != b->damage) {
        return a->damage - b->damage;
    }
    if (a->meals != b->meals) {
        return a->meals - b->meals;
    }
    float d = lc_dot(b->at, b->at) - lc_dot(a->at, a->at);
    return (d > .00001f) - (d < -.00001f);
}
static void finish(Forest *g, LcRound *r, unsigned alive) {
    int best = -1;
    unsigned ties = 0;
    for (unsigned i = 0; i < r->count; i++) {
        Bird *b = g->bird + i;
        lc_points(r, i, b->hp);
        if (b->best >= 3 || b->kills >= 2 || b->interrupts >= 2 ||
            (b->attempts >= 5 && 5 * b->damage >= 4 * b->attempts) || b->meals >= 3) {
            lc_badge(r, i);
        }
        if (!b->hp && (alive || b->death != 1)) {
            continue;
        }
        int order = best < 0 ? 1 : compare(b, g->bird + best);
        if (order > 0) {
            best = (int)i;
            ties = 1;
        } else if (!order && !lc_rand(r, ++ties)) {
            best = (int)i;
        }
    }
    if (best < 0) {
        lc_win(r, -2);
        return;
    }
    lc_highlight(r, best, "Lord of the Forest", 30);
    lc_win(r, best);
}
static void resolve(Forest *g, LcRound *r, Command *input) {
    int hits[LC_PLAYERS];
    unsigned impacts = 0, damaged = 0;
    for (unsigned i = 0; i < r->count; i++) {
        Bird *b = g->bird + i;
        Command c = input[i];
        hits[i] = -1;
        if (b->death) {
            b->death++;
            continue;
        }
        if (b->shock) {
            b->shock--;
        }
        if (b->flash) {
            b->flash--;
        }
        if (b->peck) {
            b->peck--;
        }
        if (b->flight || c.fly || lc_length(c.move) > 0) {
            b->meal = 0;
        }
        if (move(g, b, c, r, i)) {
            impacts |= 1u << i;
        }
        if (!i && !b->flight) {
            g->hold = 0;
        }
        if (--b->call <= 0) {
            b->call = 480 + (int)lc_rand(r, 540);
            if (lc_dist(g->bird[g->watch].at, b->at) < 7) {
                lc_sound(r, calls[b->species]);
            }
        }
    }
    // Capture attacks against a single snapshot. Even lethal pecks trade on the same tick.
    for (unsigned i = 0; i < r->count; i++) {
        Bird *b = g->bird + i;
        Command c = input[i];
        if (!b->hp || !c.click || c.dive || b->slam || (impacts & (1u << i))) {
            continue;
        }
        if (c.seed >= 0) {
            eat(g, i, c);
            continue;
        }
        b->meal = 0;
        if (b->cool) {
            if (!i) {
                message(g, "WAIT");
            }
            continue;
        }
        b->cool = COOLDOWN;
        b->peck = 18;
        b->attempts++;
        hits[i] = peck(g, r->count, i);
        if (!i || lc_dist(g->bird[g->watch].at, b->at) < 3) {
            lc_sound(r, "peck");
        }
        if (!i && hits[i] < 0) {
            message(g, "MISS");
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        if (impacts & (1u << i)) {
            impact(g, r, i);
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        if (hits[i] < 0) {
            continue;
        }
        unsigned j = (unsigned)hits[i];
        Bird *v = g->bird + j, *b = g->bird + i;
        if (!v->hp) {
            continue;
        }
        if (v->meal && !(damaged & (1u << j))) {
            b->interrupts++;
        }
        damaged |= 1u << j;
        v->hp--;
        v->flash = 19;
        b->damage++;
        if (!i) {
            message(g, "HIT");
        }
        if (!j) {
            message(g, "YOU WERE HIT");
        }
        if (!i || !j) {
            lc_sound(r, "hit");
        }
        if (!v->hp) {
            b->kills++;
            v->death = 1;
            v->meal = v->flight = v->knock = 0;
            v->slam = false;
            lc_sound(r, "death");
            lc_highlight(r, i, b->kills >= 2 ? "Knockout Artist" : "Finishing peck", 75 + 6 * b->kills);
        } else {
            lc_highlight(r, i, "Clean peck", 40 + b->damage);
        }
    }
    unsigned alive = 0;
    for (unsigned i = 0; i < r->count; i++) {
        Bird *b = g->bird + i;
        if (!b->hp) {
            continue;
        }
        alive++;
        if (!b->meal) {
            continue;
        }
        Seed *seed = g->seed + b->food;
        if (!seed->present) {
            b->meal = 0;
        } else if (damaged & (1u << i)) {
            b->meal = MEAL;
        } else if (!--b->meal) {
            seed->present = false;
            b->hp++;
            b->meals++;
            if (!i) {
                message(g, "+1 HP");
            }
            lc_sound(r, "seed");
            lc_highlight(r, i, "Acorn Hoarder", 45 + b->meals);
        }
    }
    if (!r->practice && (alive < 2 || r->tick + 1 >= 5400)) {
        finish(g, r, alive);
    }
    if (++g->refill >= 360) {
        g->refill = 0;
        replenish(g, r);
    }
}
static void follow(Forest *g, LcRound *r) {
    if (!g->bird[g->watch].hp || (!g->bird->hp && r->pressed & RECALL)) {
        for (unsigned j = 1; j <= r->count; j++) {
            unsigned w = (g->watch + j) % r->count;
            if (g->bird[w].hp) {
                g->watch = w;
                g->pitch = atan2f(3, 4.5f);
                break;
            }
        }
    }
    const Bird *b = g->bird + g->watch;
    float lo = 0, hi = hypotf(3, 4.5f);
    for (int k = 0; k < 10; k++) {
        float d = (lo + hi) * .5f;
        if (clear(g, b->at, b->y + .45f, lc_sub(b->at, lc_mul(b->facing, d * cosf(g->pitch))),
                  b->y + .45f + d * sinf(g->pitch), .18f, .18f)) {
            lo = d;
        } else {
            hi = d;
        }
    }
    g->boom = fmaxf(.32f, fminf(lo, g->boom + (lo - g->boom) * (1 - expf(-5 * r->dt))));
}
static void step(void *data, LcRound *r) {
    Forest *g = data;
    if (g->messageTicks && !--g->messageTicks) {
        g->last = -1;
    }
    Command input[LC_PLAYERS];
    input[0] = control(g, r);
    for (unsigned i = 1; i < r->count; i++) {
        input[i] = think(g, r, i);
    }
    if (g->bird->hp && g->bird->charge > 1 && (r->pressed & ACTION)) {
        snprintf(g->message, sizeof g->message, "Wait %.1f s", g->bird->charge / 60.f);
        g->messageTicks = 32;
    }
    resolve(g, r, input);
    follow(g, r);
    if (r->practice &&
        (!g->bird->hp || (r->count > 1 && !g->bird[1].hp) || (r->count > 2 && !g->bird[2].hp))) {
        initialize(g, r, NULL);
    }
}
#include "view.h"
LC_GAME(.id = "lord_of_the_forest", .state_size = sizeof(Forest), .mouse_aim = true, .bindings = bindings,
        .initialize = initialize, .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE},
        .badge = "Forest honours",
        .description = "Earn a combat, accuracy, interruption or acorn distinction.")
