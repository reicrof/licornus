#include <licornus/game.h>
#include "battle.h"
#include "attack.h"

static void bindings(const LcPregameContext *ctx, LcBindings *keys) {
    (void)ctx;
    lc_bind_movement(keys);
    lc_bind(keys, "fire", FIRE, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(keys, "stab", STAB, LC_KEY_MOUSE_RIGHT, 'F');
    lc_bind(keys, "grenade", GREN, 'G', 0);
    lc_bind(keys, "reload", RELOAD, 'R', 0);
    lc_bind(keys, "dodge", ROLL, LC_KEY_SPACE, 0);
}
enum { SAND = 1, DEATHS };
static void tutorial(const LcPregameContext *ctx, LcTutorial *t) {
    const char *choices[] = {"Flat sand", "Sand tracks and craters", "Animated deaths", "Ragdoll deaths"};
    for (int j = 0; j < 4; j++) {
        LcGuideBlock *b = lc_guide_add(t, LC_GUIDE_CHOICE, choices[j]);
        if (!b) {
            return;
        }
        b->id = j / 2 + 1;
        b->value = j % 2;
        b->selected = ctx->settings.round.value[j / 2] == b->value;
        b->disabled = !ctx->authority;
    }
}
static LcConfigureResult configure(const LcPregameContext *ctx, const LcTutorialAction *a,
                                   LcSettings *out) {
    if (!ctx->authority || ctx->local >= LC_PLAYERS || a->player != ctx->players[ctx->local].id ||
        a->session != ctx->session || a->round != ctx->round || (a->id != SAND && a->id != DEATHS) ||
        (a->value != 0 && a->value != 1)) {
        return LC_REJECT_CHANGE;
    }
    out->round.value[a->id - 1] = a->value;
    return LC_RESTART_PRACTICE;
}
static void plant(Battle *g, int slot, LcXZ from, LcXZ to, bool grounded) {
    lc_sand_step(&g->sand, &g->gait[slot], g->tick, from, to, grounded);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {

    int n = r->practice ? 1 : (int)lc_clamp(r->count, 1, CAP);
    Battle *g = data;
    *g = (Battle){.n = n,
                  .practice = r->practice,
                  .cap = r->practice ? 4 : 10 + 4 * n,
                  .slots = r->practice ? 6 : 22 + 4 * n,
                  .fx = r->seed ^ 0xd309302bu,
                  .radius = fminf(20, 8 * sqrtf(n)),
                  .spawn = r->practice ? .3f : 1,
                  .cratesAt = r->practice ? 240 : 1800};
    if (context) {
        g->ragdolls = context->settings.round.value[DEATHS - 1] == 1;
        if (context->settings.round.value[SAND - 1] == 1) {
            g->sand.width = 2 * g->radius + 32;
        }
    }
    for (int i = 0; i < n; i++) {
        float yaw = -2 * LC_PI * i / n;
        g->p[i] = (Soldier){.pos = wheel(yaw, g->radius * .55f),
                            .dir = lc_forward(yaw),
                            .mag = 5,
                            .hp = 5,
                            .grenades = 2,
                            .award = -100,
                            .pain = -100,
                            .flash = -100};
    }
    g->focus = g->p->pos;
    g->aim = lc_add(g->focus, (LcXZ){0, 6});
}
static LcVec eye_offset(const Battle *g) { return g->practice ? (LcVec){0, 11, 5} : (LcVec){0, 30, 9}; }
static float fov(const Battle *g) { return (g->practice ? 48 : 46) * LC_PI / 180; }
static Input controls(Battle *g, const LcRound *r) {
    if (!r->inputActive) {
        return (Input){.aim = g->aim};
    }
    if (r->pointer.inside) {
        LcVec offset = eye_offset(g);
        LcVec ray = lc_ray(lc_vmul(offset, -1), fov(g), 16.f / 9, r->pointer);
        LcVec cursor = lc_ground_hit(lc_vadd(offset, lc_xyz(g->focus, 0)), ray, lc_xyz(g->aim, 0));
        g->aim = (LcXZ){cursor.x, cursor.z};
    }
    return (Input){
        .move = {!!(r->held & RIGHT) - !!(r->held & LEFT), !!(r->held & GUARD) - !!(r->held & BOOST)},
        .aim = g->aim,
        .pressed = r->pressed,
        .fire = r->held & FIRE};
}
// Rival players see threats and drops on the same field as the human.
// Commit to visible dodge directions. No aim or damage bonus.
static Input rival(Battle *g, LcRound *r, int seat) {
    Soldier *p = g->p + seat;
    Input in = {.aim = lc_add(p->pos, p->dir)};
    if (!p->hp) {
        return in;
    }
    Enemy *victim = NULL;
    float near = 100;
    for (int i = 0; i < g->slots; i++) {
        Enemy *e = g->enemy + i;
        if (!alive(e)) {
            continue;
        }
        float d = lc_dist(p->pos, e->pos);
        if (d < near) {
            near = d;
            victim = e;
        }
    }
    if (victim) {
        LcXZ lead = lc_mul(victim->dir, victim->speed * near / 90);
        in.aim = lc_add(victim->pos, lead);
        in.fire = near < 26;
        if (near <= 1.55f) {
            in.pressed |= STAB;
        }
        if (near > 3 && near < 18 && lc_rand(r, 72) == 0) {
            in.pressed |= GREN;
        }
        if (near > 9 && !p->gun && p->mag <= 2 && !p->bolt) {
            in.pressed |= RELOAD;
        }
    }
    LcXZ goal = wheel(-2 * LC_PI * seat / g->n + g->tick * .0012f, g->radius * .53f);
    if (!p->power) {
        float best = 40;
        for (int i = 0; i < g->drops; i++) {
            float d = lc_dist(p->pos, g->crate[i].at);
            if (d < best && g->crate[i].time < 180) {
                best = d;
                goal = g->crate[i].at;
            }
        }
    }
    if (lc_dist(goal, p->pos) > .85f) {
        in.move = lc_direction(lc_sub(goal, p->pos));
    }
    if (victim && near < 2.7f && p->swing) {
        in.move = lc_direction(lc_sub(p->pos, victim->pos));
    }
    for (int i = 0; i < g->blasts; i++) {
        Blast *b = g->blast + i;
        if (b->owner < 0 && b->time < 65 && lc_dist(p->pos, b->at) < 3.4f) {
            in.move = lc_direction(lc_sub(p->pos, b->at));
            if (b->time < 20) {
                in.pressed |= ROLL;
            }
        }
    }
    if (!p->recover && !(g->tick % 9)) {
        for (int i = 0; i < g->shots; i++) {
            Bullet *b = g->bullet + i;
            if (b->owner < 0 && lc_sweep(lc_sub(b->pos, p->pos), lc_mul(b->delta, 14), NULL) < .62f &&
                lc_rand(r, 3)) {
                in.pressed |= ROLL;
                in.move = lc_direction((LcXZ){b->delta.z, -b->delta.x});
                break;
            }
        }
    }
    return in;
}
static int place(const Battle *g, int i) {
    const Soldier *a = g->p + i;
    int rank = 1;
    for (int j = 0; j < g->n; j++) {
        const Soldier *b = g->p + j;
        if (b->points != a->points) {
            rank += b->points > a->points;
        } else if (b->kills != a->kills) {
            rank += b->kills > a->kills;
        } else if (b->best != a->best) {
            rank += b->best > a->best;
        } else {
            rank += j < i;
        }
    }
    return rank;
}
static void step(void *data, LcRound *r) {
    Battle *g = data;
    g->tick++;
    if (!g->practice && g->tick > LAST) {
        if (g->tick == LAST + SUMMARY) {
            for (int i = 0; i < g->n; i++) {
                const Soldier *p = g->p + i;
                int rank = place(g, i);
                lc_place(r, i, rank);
                lc_stat(r, i, 0, "Points", "%d", p->points);
                lc_stat(r, i, 1, "Eliminations", "%d", p->kills);
                lc_stat(r, i, 2, "Best combo", "%d", p->best);
                if (rank == 1) {
                    lc_win(r, i);
                }
            }
        }
        return;
    }
    if (g->tick == 1 || (!g->practice && g->tick == RUSH)) {
        lc_sound(r, "officerwhistle0");
    }
    for (int i = 0; i < g->n; i++) {
        LcXZ from = g->p[i].pos;
        player(g, r, i, i ? rival(g, r, i) : controls(g, r));
        plant(g, i, from, g->p[i].pos, g->p[i].hp && !g->p[i].roll);
    }
    LcXZ prior[SLOTS];
    if (g->sand.width) {
        for (int i = 0; i < g->slots; i++) {
            prior[i] = g->enemy[i].pos;
        }
    }
    enemies(g, r);
    if (g->sand.width) {
        for (int i = 0; i < g->slots; i++) {
            plant(g, CAP + i, prior[i], g->enemy[i].pos, alive(g->enemy + i));
        }
    }
    projectiles(g, r);
    supplies(g, r);
    if (g->p->hp > 0 && g->p->hp <= 2 && !(g->tick % 75)) {
        lc_sound(r, "heartbeat0");
    }
    LcXZ ahead = lc_limit(lc_mul(lc_sub(g->aim, g->p->pos), g->practice ? .3f : .35f), g->practice ? 4 : 9);
    LcXZ goal = g->p->hp ? lc_add(g->p->pos, ahead) : g->p->pos;
    g->focus = lc_add(g->focus, lc_mul(lc_sub(goal, g->focus), 1 - expf(-6 * dt)));
    if (!g->practice && g->tick == LAST) {
        r->music = LC_MUSIC_SILENT;
        lc_sound(r, "victory0");
        for (int i = 0; i < g->n; i++) {
            if (place(g, i) == 1) {
                lc_highlight(r, i, "Top of the squad", 38);
            }
        }
    }
}
#include "field.h"
#include "hud.h"
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Battle *g = data;
    if (g->sand.width) {
        s->sand = g->sand;
        s->sand.tick = g->tick;
    }
    battlefield(g, r, s, -1);
    display(g, r, s);
}
LC_GAME(.id = "frontline_arcade", .actor_capacity = LC_PLAYERS, .configure = configure,
        .tutorial = tutorial, .state_size = sizeof(Battle), .bindings = bindings, .initialize = initialize,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION, .timing = timing, .draw = intro},
        .badge = "Hold the line", .description = "Eliminate ten attackers without going down.")
