#include <licornus/game.h>
#include "field.h"
#include "grove.h"
#include "weapons.h"
static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind_movement(b);
    lc_bind(b, "fire", ACTION, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(b, "use", USE, LC_KEY_MOUSE_RIGHT, 0);
    lc_bind(b, "first", FIRST, '1', 0);
    lc_bind(b, "second", SECOND, '2', 0);
    lc_bind(b, "third", THIRD, '3', 0);
}
static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Match *g = state;
    *g = (Match){.n = lc_clamp(r->count, 1, N), .practice = r->practice, .hover = -1};
    for (int i = 0; i < WALLS; i++) {
        g->wall[i] = 50;
    }
    for (int i = 0; i < 8; i++) {
        g->pad[i].kind = lc_rand(r, 5) + 1;
    }
    for (int i = 0; i < g->n; i++) {
        lc_points(r, i, 0);
        g->p[i].next = i ? lc_rand(r, 3) : STRIKER;
        deploy(g, i, i * 12 / g->n);
    }
}
static float card(int i) { return 276 + 248 * i; }
static void choice(Match *g, LcRound *r) {
    unsigned key[] = {FIRST, SECOND, THIRD};
    g->hover = -1;
    if (g->playing && g->p->hp) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        bool over = lc_over(r->pointer, card(i), 189, 232, 192);
        if (over) {
            g->hover = i;
        }
        if ((r->pressed & key[i]) || ((r->pressed & ACTION) && over)) {
            g->p->next = i;
            g->p->chosen = true;
            lc_sound(r, "pickup");
        }
    }
}
static LcVec camera(const Match *g) {
    const Tank *p = g->p;
    LcVec focus = lc_xyz(p->pos, spec[p->kind].height);
    LcVec eye = lc_vsub(focus, lc_vmul(lc_aim(LC_PI - g->yaw, -g->pitch), g->boom));
    eye.y = fmaxf(.6f, eye.y);
    return eye;
}
static void chase(Match *g) {
    const Tank *p = g->p;
    const Spec *s = spec + p->kind;
    V goal = offset(p->pos, g->yaw, -cosf(g->pitch) * s->distance);
    float h = s->height + sinf(g->pitch) * s->distance;
    float t = trace(g, p->pos, goal, fmaxf(1.5f, h - .5f), NULL);
    float desired = t < 1 ? fmaxf(1.8f, s->distance * t - .4f) : s->distance;
    g->boom = fminf(desired, g->boom + dt * 6);
}
static Input human(Match *g, const LcRound *r) {
    g->yaw = lc_wrap_angle(g->yaw - .00384f * r->pointer.dx);
    g->pitch = lc_clamp(g->pitch + .00384f * r->pointer.dy, -5 * rad, 35 * rad);
    LcVec eye = camera(g), f = lc_aim(LC_PI - g->yaw, -g->pitch);
    V origin = lc_xz(eye);
    float distance = f.y < -.01f ? fminf(90, (1.3f - eye.y) / f.y) : 90;
    V travel = lc_mul(lc_xz(f), distance);
    float t = trace(g, origin, lc_add(origin, travel), 3, NULL);
    V delta = lc_sub(lc_add(origin, lc_mul(travel, t)), g->p->pos);
    return (Input){!!(r->held & BOOST) - !!(r->held & GUARD), !!(r->held & LEFT) - !!(r->held & RIGHT),
                   lc_length(delta) < 3 ? g->yaw : lc_bearing(delta),
                   ((r->held | r->pressed) & ACTION) != 0, (r->pressed & USE) != 0};
}
// Steer toward clear corridors, accounting for the actual class radius. Rivals
// turn their turrets independently and fire through breakable cover.
static float route(const Match *g, const Tank *p, V goal, int sign) {
    float angle = lc_bearing(lc_sub(goal, p->pos)), best = -1e6f, heading = angle;
    for (int j = -9; j <= 9; j++) {
        float a = angle + j * .28f, advance = 0;
        for (int k = 1; k <= 9; k++) {
            V sample = offset(p->pos, a, 1.45f * k), check = sample;
            if (resolve(g, &check, spec[p->kind].radius) && lc_dist(sample, check) > .05f) {
                break;
            }
            advance += 1;
        }
        float score = advance * 2 - fabsf((float)j) * 1.2f - fabsf(lc_wrap_angle(a - p->heading)) * 1.85f +
                      (j * sign > 0 ? .35f : 0);
        if (score > best) {
            heading = a;
            best = score;
        }
    }
    return heading;
}
static Input rival(Match *g, int id) {
    Tank *p = g->p + id;
    float nearest = 1000, dist = 999;
    const Tank *target = NULL;
    bool visible = false;
    for (int j = 0; j < g->n; j++) {
        const Tank *q = g->p + j;
        if (j == id || !q->hp) {
            continue;
        }
        float d = lc_dist(q->pos, p->pos);
        int wall;
        bool clear = trace(g, p->pos, q->pos, 0, &wall) >= 1 || (p->kind != JEEP && wall >= 0);
        float cost = d + (!clear ? 36 : 0);
        if (cost < nearest) {
            target = q;
            nearest = cost;
            dist = d;
            visible = clear;
        }
    }
    V goal = target ? target->pos : (V){0};
    const Spec *s = spec + p->kind;
    if (!visible || dist > 40) {
        float best = fminf(38, dist * .66f);
        for (int j = 0; j < 8; j++) {
            int kind = g->pad[j].kind;
            if (!kind || (kind == REPAIR ? p->hp >= s->hp : p->held != EMPTY)) {
                continue;
            }
            float d = lc_dist(pads[j], p->pos);
            if (d < best) {
                best = d;
                goal = pads[j];
            }
        }
    }
    if (g->tick >= p->decide) {
        p->steering = route(g, p, goal, id % 2 ? 1 : -1);
        p->decide = g->tick + 12;
    }
    if (p->failure > 17) {
        p->reverse = g->tick + 80;
        p->failure = 0;
        p->steering = p->heading + (id % 2 ? 1 : -1) * 1.65f;
        p->decide = p->reverse;
    }
    float error = lc_wrap_angle(p->steering - p->heading);
    float move = g->tick < p->reverse   ? -.9f
                 : visible && dist < 17 ? .07f
                                        : lc_clamp(1.4f - fabsf(error), 0, 1);
    float steer = lc_clamp(error * 3, -1, 1);
    V lead = target ? offset(target->pos, target->heading, .83f * target->speed * dist / s->speed) : goal;
    float aim = lc_bearing(lc_sub(lead, p->pos)) + .031f * sinf(3 * dt * g->tick + id);
    bool fire = visible && dist < s->range && fabsf(lc_wrap_angle(aim - p->gun)) < .11f;
    bool use = p->held && g->tick >= p->toolAt &&
               (p->held == TURBO || (p->held == MINE && dist < 36) || (p->held == SHIELD && dist < 55) ||
                (p->held == MISSILE && fire));
    if (use) {
        p->toolAt = g->tick + 48;
    }
    return (Input){move, steer, aim, fire, use};
}
static void finish(const Match *g, LcRound *r, int forced) {
    unsigned draw[N];
    for (int i = 0; i < g->n; i++) {
        draw[i] = lc_rand(r, 1u << 24);
    }
    for (int i = 0; i < g->n; i++) {
        const Tank *p = g->p + i;
        int place = 1;
        for (int j = 0; j < g->n && i != forced; j++) {
            const Tank *q = g->p + j;
            if (j == forced || q->score > p->score ||
                (q->score == p->score &&
                 (q->deaths < p->deaths ||
                  (q->deaths == p->deaths && (draw[j] < draw[i] || (draw[j] == draw[i] && j < i)))))) {
                place++;
            }
        }
        lc_place(r, i, place);
        lc_stat(r, i, 0, "Score", "%d", p->score);
        lc_stat(r, i, 1, "Kills", "%d", p->kills);
        lc_stat(r, i, 2, "Deaths", "%d", p->deaths);
        if (place == 1) {
            lc_highlight(r, i, "Last salvo", 35);
            lc_win(r, i);
        }
    }
}
// Slots follow individual tanks even when two nearby engines swap distance order.
static void engines(Match *g, LcRound *r) {
    static const float idle[] = {1, .82f, .68f}, level[] = {.85f, 1, 1.15f};
    if (!g->tick || !(g->tick % 15)) {
        g->audible = 1;
        for (int j = 0; j < 3; j++) {
            int next = -1;
            float best = 45;
            for (int i = 1; i < g->n; i++) {
                float d = lc_dist(g->p->pos, g->p[i].pos);
                if (g->p[i].hp && !(g->audible & (1u << i)) && d < best) {
                    best = d;
                    next = i;
                }
            }
            if (next < 0) {
                break;
            }
            g->audible |= 1u << next;
        }
    }
    for (int i = 0; i < g->n; i++) {
        const Tank *p = g->p + i;
        if (!p->hp || !(g->audible & (1u << i))) {
            continue;
        }
        float load = lc_clamp(fabsf(p->rate) / spec[p->kind].forward, 0, 1);
        if (r->practice && load < .01f) {
            continue;
        }
        lc_loop_at(r, i, p->kind == JEEP ? "car" : "truck", lc_xyz(p->pos, 1), i ? 7 : 14, 55,
                   (i ? .55f : .6f) * level[p->kind] * (.6f + .4f * load), idle[p->kind] + .45f * load);
    }
}
static void step(void *data, LcRound *r) {
    Match *g = data;
    choice(g, r);
    if (!g->playing) {
        engines(g, r);
        if (!g->p->chosen && ++g->select < 480) {
            return;
        }
        g->playing = true;
        for (int i = 0; i < g->n; i++) {
            deploy(g, i, i * 12 / g->n);
        }
        lc_sound(r, "respawn");
        return;
    }
    g->tick++;
    for (int i = 0; i < g->n; i++) {
        Tank *p = g->p + i;
        if (!p->hp) {
            if (!i) {
                g->yaw = lc_wrap_angle(g->yaw - 14 * rad * dt);
            }
            if (g->tick >= p->respawn) {
                if (i) {
                    p->next = lc_rand(r, 3);
                }
                deploy(g, i, farthest(g, r, i));
                cue(r, "respawn", p->pos);
            }
            continue;
        }
        if (p->shieldEnd <= g->tick) {
            p->shield = 0;
        }
        Input in = i ? rival(g, i) : human(g, r);
        if (in.use) {
            power(g, r, i);
        }
        V from = p->pos;
        drive(g, p, in);
        float tread = .85f * spec[p->kind].radius;
        g->travel[i] += lc_dist(from, p->pos);
        if (g->travel[i] >= 1.65f * tread) {
            g->travel[i] -= 1.65f * tread;
            lc_mark(&g->tracks, g->tick, LC_TREAD, lc_xyz(p->pos, 0), tread, p->heading);
        }
        if (in.fire) {
            shoot(g, r, i, false);
        }
    }
    separate(g);
    projectiles(g, r);
    supplies(g, r);
    chase(g);
    engines(g, r);
    if (!g->practice) {
        int winner = -1;
        for (int i = 0; i < g->n; i++) {
            if (g->p[i].score >= 10) {
                winner = i;
                break;
            }
        }
        if (winner >= 0 || g->tick >= DURATION) {
            finish(g, r, winner);
        }
    }
}
#include "view.h"
LC_GAME(.id = "tank_rumble", .scenery = grove, .sceneryCount = sizeof grove / sizeof *grove,
        .state_size = sizeof(Match), .bindings = bindings, .initialize = initialize, .step = step,
        .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Armor ace",
        .description = "Destroy three rivals without losing a tank.")
