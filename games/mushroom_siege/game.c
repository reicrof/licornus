#include <licornus/game.h>
#include "level.h"
#include "movement.h"
#include "combat.h"
#include "bots.h"

static void bindings(const LcPregameContext *ctx, LcBindings *keys) {
    (void)ctx;
    lc_bind_movement(keys);
    lc_bind(keys, "jump", ACTION, LC_KEY_SPACE, 'Z');
    lc_bind(keys, "run", SPRINT, LC_KEY_SHIFT, 'X');
    lc_bind(keys, "deploy", DEPLOY, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(keys, "pan", PAN, LC_KEY_MOUSE_RIGHT, LC_KEY_MOUSE_MIDDLE);
    lc_bind(keys, "release", LEAVE, 'Q', 0);
}
static bool overview(const Siege *g) { return g->player->hero < 0 && !g->player->body; }
static float damp(float x, float target, float *velocity, float seconds) {
    float w = 2 / seconds, k = expf(-w / 60), step = (*velocity + w * (x - target)) / 60;
    *velocity = k * (*velocity - w * step);
    return target + (x - target + step) * k;
}
static float pixels(const View *v) { return (569 - 179 * v->zoom) / (13.6f + 8.4f * v->zoom); }
static void camera(Siege *g, bool snapNow) {
    View *v = &g->view;
    float z = overview(g) ? 1 : 0;
    v->zoom = snapNow ? z : damp(v->zoom, z, &v->vz, .18f);
    Actor *a = actor(g, 0);
    float scale = pixels(v), half = 640 / scale;
    float x = v->pan, y = 10;
    if (a) {
        x = a->p.x + 3 + (x - a->p.x - 3) * v->zoom;
        y = lc_clamp(a->p.y + 3, 7.2f, HEIGHT - 1);
        y += (10 - y) * v->zoom;
    } else if (!z) {
        x = g->start.x + 6;
        y = 7.2f;
    }
    y += (37.5f + 19.5f * v->zoom) / scale;
    x = lc_clamp(x, half, g->width - half);
    if (snapNow || hypotf(x - v->x, y - v->y) > 50) {
        v->x = x;
        v->y = y;
        v->vx = v->vy = 0;
    } else {
        v->x = damp(v->x, x, &v->vx, .15f);
        v->y = damp(v->y, y, &v->vy, .15f);
    }
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Siege *g = data;
    *g = (Siege){.n = r->count, .heroes = lc_clamp(r->count / 4, 1, 3), .view.pan = 24, .finish = -1};
    if (r->practice) {
        g->n = g->heroes = 1;
    }
    level(g, r->practice ? 0 : lc_rand(r, 2));
    unsigned seats[LC_PLAYERS];
    lc_shuffle(&r->seed, seats, g->n);
    for (int j = 0; j < g->n; j++) {
        int i = r->practice ? j : (int)seats[j];
        g->player[i] = (Player){.hero = j < g->heroes ? j : -1,
                                .coins = j < g->heroes ? 0 : 5,
                                .tie = j,
                                .think = 100 + lc_rand(r, 300)};
        if (j < g->heroes) {
            respawn(g, i);
        }
    }
    camera(g, true);
}
static bool field(float y) { return y >= 222 && y < 612; }
static Point pointer(const View *v, LcPointer p) {
    return (Point){v->x + (p.x * 1280 - 640) / pixels(v), v->y + (360 - p.y * 720) / pixels(v)};
}
static int card_at(const View *v, float x, float y) {
    float u = x + v->tray * STEP - 12;
    if (y < 136 || y >= 208 || u < 0 || u >= STEP * CARDS || x < 12 || x >= 1270 ||
        fmodf(u, STEP) >= STEP - 6) {
        return 0;
    }
    return GOOMBA + (int)(u / STEP);
}
static void place_input(Siege *g, LcRound *r, int dir) {
    View *v = &g->view;
    LcPointer p = r->pointer;
    float x = p.x * 1280, y = p.y * 720;
    v->pan += dir * (28.f / 60);
    if (p.inside && y >= 114 && y < 222) {
        if (p.wheel) {
            v->tray = lc_clamp(v->tray + (p.wheel < 0 ? 1 : -1), 0, CARDS - SLOTS);
        }
        if (!v->dragging && g->tick >= v->edgeTick && (x < 38 || x > 1242)) {
            v->tray = lc_clamp(v->tray + (x > 640 ? 1 : -1), 0, CARDS - SLOTS);
            v->edgeTick = g->tick + 20;
        }
    }
    if (p.inside && field(y)) {
        v->pan -= p.wheel * 4;
        if (r->held & PAN && !(r->pressed & PAN)) {
            v->pan -= (x - v->lastX) / pixels(v);
        }
        if (v->selected && (x < 38 || x > 1242)) {
            v->pan += (x > 640 ? 24 : -24) / 60.f;
        }
    }
    v->lastX = x;
    bool drop = false;
    if (p.inside && (r->pressed & DEPLOY)) {
        int choice = card_at(v, x, y);
        if (choice) {
            v->selected = choice;
            v->dragging = true;
            v->feedback = 0;
        } else if (y >= 619 && y <= 677 && x >= 24 && x < 1256) {
            v->map = true;
        } else if (field(y)) {
            if (v->selected) {
                drop = true;
            } else {
                v->pan = pointer(v, p).x;
            }
        }
    }
    if (v->map) {
        v->pan = (x - 24) / 1232 * g->width;
    }
    if (r->released & DEPLOY) {
        drop |= v->dragging && p.inside && field(y);
        v->dragging = v->map = false;
    }
    v->pan = lc_clamp(v->pan, 0, g->width);
    if (drop && v->selected) {
        v->message = deploy(g, r, 0, v->selected, pointer(v, p));
        v->feedback = g->tick + 120;
        v->selected = 0;
    }
}
static Input local(Siege *g, LcRound *r) {
    if (!r->inputActive) {
        g->view.selected = 0;
        g->view.map = g->view.dragging = false;
        return (Input){0};
    }
    int x = !!(r->held & RIGHT) - !!(r->held & LEFT);
    if (overview(g)) {
        place_input(g, r, x);
        return (Input){0};
    }
    Actor *a = actor(g, 0);
    if (!a) {
        return (Input){0};
    }
    if (!hero(a->kind) && (r->pressed & LEAVE)) {
        remove_actor(g, a);
        return (Input){0};
    }
    return (Input){.x = x,
                   .y = !!(r->held & BOOST) - !!(r->held & GUARD),
                   .duck = r->held & GUARD,
                   .jump = r->pressed & ACTION,
                   .hold = r->held & ACTION,
                   .run = r->held & SPRINT,
                   .action = r->pressed & (SPRINT | DEPLOY)};
}
static void results(Siege *g, LcRound *r) {
    unsigned winners = 0;
    int leader = -1;
    for (int i = 0; i < g->n; i++) {
        Player *p = g->player + i;
        bool runner = p->hero >= 0;
        if (runner == (g->team == 1)) {
            winners |= 1u << i;
            if (leader < 0 || p->kills > g->player[leader].kills ||
                (p->kills == g->player[leader].kills && p->tie < g->player[leader].tie)) {
                leader = i;
            }
        }
        lc_stat(r, i, 0, "Team", runner ? "Hero" : "Enemy");
        lc_stat(r, i, 1, "Kills", "%d", p->kills);
        lc_stat(r, i, 2, "Deaths", "%d", p->deaths);
        if (runner) {
            lc_stat(r, i, 3, "Best", "%.0f%%", fminf(100, 100 * p->far / g->flag.x));
        }
    }
    if (g->finish >= 0) {
        leader = g->finish;
    }
    if (g->team == 2) {
        lc_highlight(r, leader, "Held the line", 35);
    }
    lc_share_win(r, winners);
    r->winner = leader;
}
static void step(void *data, LcRound *r) {
    Siege *g = data;
    if (g->team) {
        if (++g->finishTick >= 150) {
            results(g, r);
        }
        return;
    }
    int before = g->player->coins;
    Actor *self = actor(g, 0);
    bool enemyView = self && !hero(self->kind);
    float lastX = self ? self->p.x : 0, vy = self ? self->v.y : 0;
    int power = self ? self->power : 0;
    Input inputs[LC_PLAYERS] = {0};
    inputs[0] = local(g, r);
    if (!r->practice) {
        for (int i = 1; i < g->n; i++) {
            inputs[i] = g->player[i].hero >= 0 ? runner(g, i) : guard(g, r, i);
        }
    }
    g->tick++;
    for (int i = 0; i < g->n; i++) {
        Player *p = g->player + i;
        if (p->hero < 0) {
            if (!(g->tick % 300) && p->coins < 999) {
                p->coins++;
            }
        } else if (!p->body && g->tick >= p->respawn) {
            respawn(g, i);
        }
    }
    int count = g->count;
    for (int i = 0; i < count; i++) {
        Actor *a = g->actors + i;
        if (a->dead || g->tick < a->active) {
            continue;
        }
        if (a->expires && a->expires <= g->tick) {
            remove_actor(g, a);
            continue;
        }
        Input in = controlled(g, a) ? inputs[a->owner] : (Input){0};
        if (hero(a->kind)) {
            hero_step(g, r, a, in);
        } else if (enemy(a->kind)) {
            enemy_step(g, r, a, in);
        } else if (a->kind >= FIRE) {
            projectile(g, a);
        } else {
            pickup(g, a);
        }
        if (a->p.y < -5 || a->p.x < -.5f || a->p.x > g->width + .5f) {
            if (hero(a->kind)) {
                die(g, r, a, -1);
            } else {
                remove_actor(g, a);
            }
        }
    }
    contacts(g, r);
    compact(g);
    if (!g->team && g->tick >= LIMIT) {
        g->team = 2;
    }
    Actor *now = actor(g, 0);
    if (enemyView && !now) {
        g->view.pan = lastX;
    }
    if (g->player->coins > before || (now && now->power > power)) {
        lc_sound(r, "coin");
    } else if (!self && now) {
        lc_sound(r, "deploy");
    } else if (now && now->v.y > 8 && vy <= 0) {
        lc_sound(r, "jump");
    }
    camera(g, false);
}
#include "view.h"
LC_GAME(.id = "mushroom_siege", .state_size = sizeof(Siege), .bindings = bindings, .initialize = initialize,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Double trouble",
        .description = "Defeat two opposing characters in the same siege.")
