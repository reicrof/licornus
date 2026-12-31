// Keep grazing impacts consistent between the Zig build and the sanitizer build.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif
#include <licornus/game.h>
#include "court.h"
#include "foam.h"

static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind_movement(b);
    lc_bind(b, "fire", ACTION, LC_KEY_MOUSE_LEFT, 0);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Match *g = data;
    *g = (Match){.n = r->count, .next = 600};
    unsigned order[LC_PLAYERS];
    lc_shuffle(&r->seed, order, g->n);
    r->music = 1 + lc_rand(r, 3);
    for (int i = 0; i < g->n; i++) {
        Player *p = g->player + i;
        p->order = order[i];
        float angle = order[i] * (2 * LC_PI / g->n);
        p->previous = p->spawn = lc_xz(lc_vmul(lc_aim(angle, 0), 13));
        p->yaw = p->initial = angle + LC_PI;
        p->body = lc_character_spawn(lc_xyz(p->spawn, 0), r->capabilities);
        p->body.yaw = LC_PI - p->yaw;
        p->body.speed = 6;
        p->body.motor.facing = LC_FACE_LOOK;
        p->loaded = true;
        p->next = 40 + lc_rand(r, 55);
        lc_points(r, i, 0);
    }
    for (int i = 0; i < 20; i++) {
        g->darts[g->count++] = (Dart){.at = lc_xyz(safe_ground(g, r), .09f), .id = ++g->id};
    }
}
static bool ahead(const Player *p, const Player *q) {
    if (p->score != q->score) {
        return p->score > q->score;
    }
    if (p->last != q->last) {
        return p->last < q->last;
    }
    return p->order < q->order;
}
static void standings(const Match *g, int *order) {
    for (int i = 0; i < g->n; i++) {
        int j = i;
        while (j && ahead(g->player + i, g->player + order[j - 1])) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
    }
}
// Walk to the nearer edge of the first obstruction, then around its corner.
static LcXZ navigate(LcXZ start, LcXZ goal) {
    LcXZ move = lc_sub(goal, start);
    float near = 2;
    LcXZ dest = goal;
    for (int k = 0; k < 4; k++) {
        LcVec normal;
        float t = lc_cast_box(lc_xyz(lc_sub(start, cover[k]), 0), lc_xyz(move, 0), (LcVec){1.85f, 1, 2.35f},
                              &normal);
        if (t >= near) {
            continue;
        }
        near = t;
        float best = 1.e6f;
        for (int sign = -1; sign <= 1; sign += 2) {
            LcXZ offset = {2.05f * (normal.x ? normal.x : sign), 2.55f * (normal.z ? normal.z : sign)};
            LcXZ candidate = lc_add(cover[k], offset);
            float distance = lc_dist(candidate, start) + lc_dist(candidate, goal);
            if (distance < best) {
                best = distance;
                dest = candidate;
            }
        }
    }
    return lc_direction(lc_sub(dest, start));
}
static LcIntent bot(Match *g, LcRound *r, int i, bool *click) {
    Player *p = g->player + i;
    LcXZ at = position(p), goal = {0};
    float best = 100, distance = 100;
    int target = -1;
    for (int j = 0; j < g->n; j++) {
        if (i == j) {
            continue;
        }
        Player *q = g->player + j;
        float d = lc_dist(at, position(q));
        bool clear = !solid_hit(eye(p), lc_vsub(eye(q), eye(p)), foam).kind;
        float cost = d + (clear ? 0 : 26);
        if (cost < best) {
            best = cost;
            target = j;
            distance = d;
        }
    }
    bool visible = target >= 0 && distance == best;
    if (g->tick >= p->think) {
        p->targetError = unit(r) * 2 - 1;
        p->think = g->tick + 16 + lc_rand(r, 14);
    }
    LcXZ move = {0};
    if (target >= 0) {
        Player *q = g->player + target;
        bool bomb = p->weapon == GRENADE;
        float time = bomb ? 1.2f : distance / 30;
        LcXZ aim = lc_sub(lc_add(position(q), lc_mul(q->velocity, time * .76f)), at);
        float yaw = atan2f(aim.x, -aim.z) + p->targetError * .078f;
        float pitch = bomb ? lc_clamp((distance - 10) * .055f, -.4f, .37f)
                           : atan2f(-.45f + 1.5f * time * time, distance);
        float diff = remainderf(yaw - p->yaw, 2 * LC_PI);
        p->yaw += lc_clamp(diff, -.088f, .088f);
        p->pitch += lc_clamp(pitch - p->pitch, -.06f, .06f);
        if (visible && fabsf(diff) < .07f && fabsf(pitch - p->pitch) < .07f && g->tick >= p->next &&
            (p->weapon || p->loaded) && g->tick >= p->swap && g->tick >= p->reload) {
            *click = true;
            p->next = g->tick + 54 + lc_rand(r, 42);
        }
        goal = position(q);
        LcXZ line = lc_direction(lc_sub(goal, at));
        if (!visible || distance > 10) {
            move = navigate(at, goal);
        } else {
            move = lc_add(lc_mul((LcXZ){-line.z, line.x}, ((i + g->tick / 75) % 2) ? 1 : -1),
                          lc_mul(line, distance < 5 ? -1 : 0));
        }
    }
    if (!p->weapon) {
        best = p->loaded ? 6 : 100;
        if (!p->loaded) {
            for (int j = 0; j < g->count; j++) {
                Dart d = g->darts[j];
                if (d.flying || d.ready > g->tick + 20) {
                    continue;
                }
                float dist = lc_dist(at, lc_xz(d.at));
                if (dist < best) {
                    best = dist;
                    goal = lc_xz(d.at);
                }
            }
        }
        for (int j = 0; j < g->stock; j++) {
            float d = lc_dist(at, g->pickup[j].at) * .45f;
            if (d < best) {
                best = d;
                goal = g->pickup[j].at;
            }
        }
        if (best < (p->loaded ? 6 : 100)) {
            move = navigate(at, goal);
        }
    }
    return (LcIntent){.x = move.x, .d = -move.z, .look = p->yaw};
}
static void step(void *data, LcRound *r) {
    Match *g = data;
    LcIntent intent[LC_PLAYERS] = {0};
    for (int i = 0; i < g->n; i++) {
        Player *p = g->player + i;
        p->previous = position(p);
        bool click = false;
        if (!i) {
            LcInput input = lc_input(r);
            input.yaw += p->initial;
            p->yaw = input.yaw;
            p->pitch = lc_clamp(input.pitch, -1.48353f, 1.48353f);
            if (input.active) {
                intent[i] = lc_player_intent(input);
                click = input.pressed & ACTION;
            }
            intent[i].look = p->yaw;
        } else if (!r->practice) {
            intent[i] = bot(g, r, i, &click);
        } else {
            intent[i].look = p->yaw;
        }
        if (click) {
            fire(g, r, i);
        }
    }
    g->tick++;
    for (int i = 0; i < g->n; i++) {
        Player *p = g->player + i;
        lc_character_step_solo(&p->body, i, r, intent[i]);
        LcXZ at = slide(p->previous, position(p));
        p->body.x = at.x;
        p->body.distance = -at.z;
        p->velocity = lc_mul(lc_sub(at, p->previous), 60);
        if (p->swap && p->swap <= g->tick) {
            p->weapon = BLASTER;
            p->swap = 0;
        }
    }
    projectiles(g, r);
    collect(g, r);
    if (g->tick >= END) {
        int order[LC_PLAYERS];
        standings(g, order);
        for (int j = 0; j < g->n; j++) {
            int i = order[j];
            lc_place(r, i, j + 1);
            lc_stat(r, i, 0, "Hits", "%d", g->player[i].score);
            if (g->player[i].score) {
                lc_stat(r, i, 1, "Last hit", "%.2fs", g->player[i].last / 60);
            }
        }
        lc_highlight(r, order[0], "At the buzzer", 15);
        lc_win(r, order[0]);
    }
}
#include "view.h"

LC_GAME(.id = "nerf_war", .state_size = sizeof(Match), .bindings = bindings, .initialize = initialize,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Sharpshooter",
        .description = "Tag a rival from 15 metres away or tag two opponents in one blast.")
