#include <licornus/game.h>
#include "road.h"
#include "drive.h"
#include "weapons.h"

static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind(b, "left", LEFT, 'A', LC_KEY_LEFT);
    lc_bind(b, "right", RIGHT, 'D', LC_KEY_RIGHT);
    lc_bind(b, "brake", GUARD, 'S', LC_KEY_DOWN);
    lc_bind(b, "primary", PRIMARY, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(b, "hook", SECONDARY, LC_KEY_MOUSE_RIGHT, 0);
    lc_bind(b, "hazards", HAZARD_SWITCH, LC_KEY_SPACE, 0);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Race *g = data;
    *g = (Race){.n = r->practice ? 1 : r->count, .clean = r->practice};
    int slot[LC_PLAYERS];
    for (int i = 0; i < g->n; i++) {
        int j = lc_rand(r, i + 1);
        slot[i] = i;
        if (j != i) {
            slot[i] = slot[j];
            slot[j] = i;
        }
    }
    int cols = g->n > 10 ? 10 : g->n;
    for (int i = 0; i < g->n; i++) {
        Car *p = g->car + i;
        p->p = p->previous =
            (LcVec){(slot[i] % cols - (cols - 1) * .5f) * 3.8f, 0, -6.4f * (slot[i] / cols)};
        p->rank = 1;
    }
    populate(g);
    chase(g, true);
}
// Drive toward an accessible lane and dodge the next rock. A bot sees the
// same charges and release restrictions as a player.
static float auto_steer(Race *g, LcRound *r, int i) {
    Car *p = g->car + i;
    float goal = 2.1f * sinf(i * 1.91f + p->p.z * .005f), best = 111;
    bool armedHook = armed(p, g->t, HOOK);
    int targetCar = -1;
    float gap = 1000;
    for (int j = 0; j < g->n; j++) {
        Car *q = g->car + j;
        float ahead = q->p.z - p->p.z;
        if (i == j || !solid(q, g->t) || ahead < 4 || ahead > gap) {
            continue;
        }
        gap = ahead;
        targetCar = j;
    }
    if (targetCar >= 0 && g->t % 9 == i % 9) {
        Car *q = g->car + targetCar;
        float z = q->p.z + 1.15f * q->speed;
        float edge = width(z) - .3f;
        if (armed(p, g->t, MISSILE) && z - p->p.z < 158 && z < FINISH) {
            shoot(g, r, i, MISSILE, (LcVec){0},
                  (LcXZ){lc_clamp(q->p.x + q->lateral * .42f, -edge, edge), z});
        }
        if (armedHook && gap < 46) {
            float lead = gap / fmaxf(80, 180 - q->speed);
            LcVec aim = road(q->p.x + lead * q->lateral, 0, q->p.z + lead * q->speed);
            shoot(g, r, i, HOOK, lc_vsub(aim, world(p->p)), (LcXZ){0});
        }
    }
    for (int j = 0; j < g->orbs; j++) {
        Orb *o = g->orb + j;
        float d = o->at.z - p->p.z, x = fabsf(o->at.x - p->p.x);
        if (d < 0 || d > 100 || x > 1.2f + .194f * d || o->ready > g->t + 5) {
            continue;
        }
        float value = d + x * 2.5f + ((j + i * 7) % 5) * 2 - (o->kind == JUMP || o->kind == GHOST ? 5 : 0);
        if (value < best) {
            best = value;
            goal = o->at.x;
        }
    }
    for (int j = 0; j < g->hazards; j++) {
        Danger *d = g->hazard + j;
        float gapZ = d->at.z - p->p.z;
        if (d->gone || d->ice || gapZ < 0 || gapZ > 74) {
            continue;
        }
        if (gapZ > 22 && armed(p, g->t, HOOK) && g->t % 7 == i % 7) {
            shoot(g, r, i, HOOK, lc_vsub(road(d->at.x, 0, d->at.z), world(p->p)), (LcXZ){0});
        }
        if (gapZ < 48 && fabsf(d->at.x - goal) < 3 && p->end[GHOST] <= g->t) {
            goal = d->at.x - copysignf(3.6f, d->at.x);
        }
    }
    return lc_clamp((goal - p->p.x) * .38f - p->lateral * .065f, -1, 1);
}
static void validate_progress(Race *g, LcRound *r, int i) {
    Car *p = g->car + i;
    if (p->finish) {
        return;
    }
    float distance = p->p.z - p->previous.z;
    if (!(distance >= -.001f && distance <= 99 * r->dt + .002f && isfinite(p->p.x + p->p.y + p->speed))) {
        p->p = (LcVec){0, 0, p->checkpoint * 100.f};
        p->speed = p->shove = p->lateral = p->yaw = 0;
        p->end[JUMP] = p->end[MISSILE] = p->end[HOOK] = p->flip = p->ice = 0;
        p->cable = (Cable){0};
        return;
    }
    while (p->checkpoint < 43 && p->p.z >= fminf(FINISH, (p->checkpoint + 1) * 100)) {
        p->checkpoint++;
    }
    if (p->checkpoint < 43 || distance <= 0) {
        return;
    }
    float fraction = (FINISH - p->previous.z) / distance;
    p->finish = (g->t - 1 + fraction) / 60.;
    p->p.z = FINISH;
    p->speed = p->shove = p->lateral = p->yaw = 0;
    p->end[MISSILE] = p->end[HOOK] = 0;
    p->cable = (Cable){0};
    lc_highlight(r, i, p->p.y > .2f ? "Airborne finish" : "Across the line", p->p.y > .2f ? 105 : 62);
}
static void finish(Race *g, LcRound *r) {
    rank_cars(g);
    if (g->t < DEADLINE) {
        for (int i = 0; i < g->n; i++) {
            if (!g->car[i].finish) {
                return;
            }
        }
    }
    int count = 0, winner = 0;
    for (int i = 0; i < g->n; i++) {
        Car *p = g->car + i;
        if (p->rank == 1 && !lc_rand(r, ++count)) {
            winner = i;
        }
        lc_place(r, i, p->rank);
        if (p->finish) {
            lc_stat(r, i, 0, "Time (s)", "%.2f", p->finish);
        } else {
            lc_stat(r, i, 0, "Time (s)", "DNF");
        }
        lc_stat(r, i, 1, "Pickups", "%d", p->collected);
        lc_stat(r, i, 2, "Hits", "%d", p->hits);
        lc_stat(r, i, 3, "Air time", "%.2f s", p->airtime);
        if (p->hits >= 2 || p->bounces || p->latches >= 3 || p->bashes >= 3) {
            lc_badge(r, i);
        }
    }
    lc_highlight(r, winner, "Highway leader", 54);
    lc_win(r, winner);
}
static void step(void *data, LcRound *r) {
    Race *g = data;
    g->t = r->tick + 1;
    if (r->practice && r->pressed & HAZARD_SWITCH) {
        g->clean = !g->clean;
    }
    rank_cars(g);
    input(g, r);
    for (int i = 0; i < g->n; i++) {
        Car *p = g->car + i;
        p->previous = p->p;
        if (p->finish) {
            p->p.y = height(p, g->t);
            continue;
        }
        if (p->end[GHOST] == g->t) {
            event(g, r, i, "ghostoff", tint[GHOST]);
        }
        if (p->end[FIELD] == g->t) {
            event(g, r, i, "fieldoff", tint[FIELD]);
        }
        float steer = i ? auto_steer(g, r, i) : !!(r->held & RIGHT) - !!(r->held & LEFT);
        drive(g, r, i, steer, !i && (r->held & GUARD));
    }
    for (int i = 0; i < g->n; i++) {
        grapple(g, r, i);
    }
    if (!g->clean) {
        pickups(g, r);
        hazards(g, r);
    }
    collisions(g, r);
    for (int i = 0; i < g->n; i++) {
        missile(g, r, i);
    }
    for (int i = 0; i < g->n; i++) {
        Car *p = g->car + i;
        if (!p->finish) {
            validate_progress(g, r, i);
            if (p->end[JUMP] >= g->t && p->air < g->t) {
                p->airtime += p->finish ? p->finish - (g->t - 1) / 60. : 1. / 60.;
            }
        }
    }
    finish(g, r);
    Car *p = g->car;
    if (!p->finish && !r->sound[0] && g->t % 60 == 1) {
        const char *const sounds[] = {"motor0", "motor1", "motor2", "motor3", "motor4"};
        lc_sound(r, sounds[(int)lc_clamp(roundf(p->speed / 15), 0, 4)]);
    }
    chase(g, false);
}
#include "view.h"
LC_GAME(.id = "outrace_the_sun", .state_size = sizeof(Race), .bindings = bindings, .initialize = initialize,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Stunt driver",
        .description = "Bounce on a roof, hit two rivals, hook three targets or bash three cars.")
