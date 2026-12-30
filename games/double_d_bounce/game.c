#include <licornus/game.h>
#include "course.h"

typedef struct {
    float x, y, vy, rest, buffer, age, home, timing;
    int support, hearts, alive, deaths;
    bool bubble;
} Jumper;
typedef struct {
    Spring spring[SPRINGS];
    Jumper seat[LC_PLAYERS];
    float time, distance, speed;
    int collected;
    unsigned seed, count;
} Bounce;
static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind(b, "jump", ACTION, LC_KEY_SPACE, 0);
    lc_bind_movement(b);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Bounce *b = data;
    *b = (Bounce){.count = r->practice ? 1 : r->count, .seed = r->practice ? 2026 : r->seed, .speed = 2.4f};
    refresh(b->spring, b->seed, 0);
    // Enlarge only the starting pair. Keep the course's generated rhythm beyond it.
    float w = fmaxf(5.4f, b->count * .84f + .5f);
    Spring *start = b->spring;
    start->width = w;
    start->heart = false;
    start->x = 0;
    // Fit the two adjacent pads between the start and the next regular pairs.
    for (int sign = -1; sign <= 1; sign += 2) {
        Spring *next = &b->spring[sign < 0 ? SPRINGS - 1 : 1];
        const Spring *far = &b->spring[sign < 0 ? SPRINGS - 2 : 2];
        float edge = 9.4f - far->width * .5f;
        next->width = fminf(next->width, edge - w * .5f - .5f);
        next->x = sign * (edge + w * .5f) * .5f;
    }
    for (unsigned i = 0; i < b->count; i++) {
        int slot = (i + b->count / 2) % b->count;
        b->seat[i] = (Jumper){.x = start->x + (slot - (b->count - 1) * .5f) * .84f,
                              .y = start->y + .65f,
                              .support = -1,
                              .home = i ? (int)lc_rand(r, 13) - 6.f : 0,
                              .timing = lc_rand(r, 52) * .01f + .34f};
    }
}
static bool extra(const Bounce *b, LcXZ *at) {
    int wave = (int)(b->time / 8);
    float t = b->time - wave * 8;
    if (!wave || b->collected == wave || t >= 6) {
        return false;
    }
    float drop = fmaxf(0, t - 4);
    *at = wave % 2 ? (LcXZ){-17 + t * 3, 1} : (LcXZ){-6 - t * 1.5f, fmaxf(1, 10 - 4 * t)};
    at->z -= 3 * drop * drop;
    return true;
}
static int points(const Jumper *p) { return p->alive / 60 + 5 * p->hearts; }
static void crowd(const Bounce *b, float *push) {
    for (unsigned i = 0; i < b->count; i++) {
        const Jumper *p = b->seat + i;
        if (p->bubble) {
            continue;
        }
        for (unsigned j = i + 1; j < b->count; j++) {
            const Jumper *q = b->seat + j;
            float dx = q->x - p->x, dy = fabsf(q->y - p->y);
            if (q->bubble || fabsf(dx) >= .6f || dy >= .85f) {
                continue;
            }
            float f = (1 - fabsf(dx) / .6f) * (1 - dy / .85f) * .75f * (dx < 0 ? -1 : 1);
            push[i] -= f;
            push[j] += f;
        }
    }
}
// Predict the next descending crossing in screen coordinates. The bot sees
// the same moving course as the player and can miss a timed boost.
static float steer(const Bounce *b, const Jumper *p) {
    float best = 1e6f, target = p->home;
    for (int k = 0; k < SPRINGS; ++k) {
        const Spring *s = b->spring + k;
        float disc = p->vy * p->vy + 48 * (p->y - .55f - s->y - s->offset);
        if (disc < 0) {
            continue;
        }
        float t = (p->vy + sqrtf(disc)) / 24;
        if (t <= 0 || t > 2) {
            continue;
        }
        float x = s->x - b->distance - b->speed * t;
        float dx = fabsf(x - p->x), over = fmaxf(0, dx - s->width * .46f - 6.5f * t);
        float cost = over * 40 + fabsf(x - p->home) + dx * .28f - (s->heart ? 1.25f : 0);
        if (cost < best) {
            best = cost;
            target = x;
        }
    }
    return lc_clamp((target - p->x) * 2, -1, 1);
}
static void traverse(Bounce *b, LcRound *r, unsigned i, float push) {
    Jumper *p = b->seat + i;
    float dt = r->dt;
    bool jump = i ? (p->support >= 0 && p->rest > .11f && lc_rand(r, 100) < p->timing * 100)
                  : !!(r->pressed & ACTION);
    p->buffer = jump ? .16f : fmaxf(0, p->buffer - dt);
    float aim = i ? (p->support < 0 ? steer(b, p) : 0) : !!(r->held & RIGHT) - !!(r->held & LEFT);
    p->x = lc_clamp(p->x + dt * (6.5f * aim + lc_clamp(push, -.9f, .9f)), -15, 15);
    float feet = p->y - .55f;
    if (p->support >= 0) {
        Spring *s = &b->spring[p->support];
        if (fabsf(p->x - (s->x - b->distance)) > s->width * .5f + .15f) {
            p->support = -1;
        } else {
            p->y = s->y + s->offset + .55f;
            p->rest -= dt;
            s->speed -= 18 * dt;
            if (p->buffer > 0 || p->rest <= 0) {
                if (!i) {
                    lc_sound(r, p->buffer > 0 ? "leap" : "spring");
                }
                p->vy = launch(s, p->buffer > 0);
                p->support = -1;
                p->buffer = 0;
                s->speed += 2.5f;
            }
        }
    }
    if (p->support < 0) {
        p->vy -= 24 * dt;
        p->y += p->vy * dt;
        if (p->vy <= 0) {
            for (int j = 0; j < SPRINGS; j++) {
                Spring *s = b->spring + j;
                float y = s->y + s->offset, dx = p->x - (s->x - b->distance);
                if (feet < y - .15f || p->y - .55f > y || fabsf(dx) > s->width * .5f + .15f) {
                    continue;
                }
                compress(s, p->vy, dx);
                p->y = y + .55f;
                p->vy = 0;
                p->support = j;
                p->rest = .12f;
                break;
            }
        }
    }
    if (p->y < -10.5f) {
        p->bubble = true;
        p->age = 0;
        p->deaths++;
        p->support = -1;
        p->vy = 0;
        if (!i) {
            lc_sound(r, "gasp");
        }
        return;
    }
    ++p->alive;
    int old = p->hearts;
    LcXZ me = {p->x, p->y}, bonus;
    if (extra(b, &bonus) && lc_dist(me, bonus) < .85f) {
        b->collected = (int)(b->time / 8);
        p->hearts++;
    }
    for (int j = 0; j < SPRINGS; j++) {
        Spring *s = b->spring + j;
        if (s->heart && lc_dist(me, (LcXZ){s->x - b->distance + s->hx, s->y + s->hy}) < .85f) {
            ++p->hearts;
            s->heart = false;
        }
    }
    if (old != p->hearts) {
        if (!i) {
            lc_sound(r, "ring");
        }
        lc_highlight(r, i, "Heart collector", 30 + p->hearts);
    }
}
static void rescue(Bounce *b, LcRound *r, unsigned i) {
    Jumper *p = b->seat + i;
    p->age += r->dt;
    float nearest = INFINITY;
    LcXZ drift = {0, 1}, target = {0};
    for (unsigned j = 0; j < b->count; j++) {
        const Jumper *q = b->seat + j;
        if (q->bubble || q->y < -9) {
            continue;
        }
        LcXZ delta = {q->x - p->x, q->y - p->y};
        float dist = lc_length(delta);
        if (dist < nearest) {
            nearest = dist;
            target = (LcXZ){q->x, q->y};
            drift = lc_direction(delta);
        }
    }
    LcXZ input = i ? drift
                   : lc_limit((LcXZ){!!(r->held & RIGHT) - !!(r->held & LEFT),
                                     !!(r->held & BOOST) - !!(r->held & GUARD)},
                              1);
    LcXZ v = lc_length(input) > 0 ? lc_limit(lc_add(lc_mul(input, 2.8f), lc_mul(drift, .3f)), 2.8f)
                                  : lc_mul(drift, 1.35f);
    p->x = lc_clamp(p->x + v.x * r->dt, -15, 15);
    p->y = fminf(7, p->y + v.z * r->dt);
    if (p->y >= -9 && nearest < INFINITY && lc_dist(target, (LcXZ){p->x, p->y}) <= 1.3f) {
        p->bubble = false;
        p->vy = 10;
        p->buffer = 0;
        lc_highlight(r, i, "Bubble rescue", 48 + p->deaths);
    }
}
static void step(void *data, LcRound *r) {
    Bounce *b = data;
    b->time += r->dt;
    b->speed = fminf(6, 2.4f + .045f * b->time);
    b->distance += b->speed * r->dt;
    refresh(b->spring, b->seed, b->distance);
    for (int j = 0; j < SPRINGS; j++) {
        spring_step(b->spring + j, r->dt);
    }
    float push[LC_PLAYERS] = {0};
    crowd(b, push);
    for (unsigned i = 0; i < b->count; i++) {
        if (!b->seat[i].bubble) {
            traverse(b, r, i, push[i]);
        }
    }
    bool all = true;
    for (unsigned i = 0; i < b->count; i++) {
        if (b->seat[i].bubble) {
            rescue(b, r, i);
        }
        if (!b->seat[i].bubble) {
            all = false;
        }
    }
    if (r->practice) {
        if (b->seat->bubble && b->seat->age >= 2) {
            initialize(data, r, NULL);
        }
        return;
    }
    if (!all && r->tick + 1 < 5400) {
        return;
    }
    int hearts = 0;
    for (unsigned i = 0; i < b->count; i++) {
        Jumper *p = b->seat + i;
        lc_points(r, i, points(p) + (p->deaths ? 0 : 15));
        if (p->hearts > hearts) {
            hearts = p->hearts;
        }
    }
    if (hearts) {
        for (unsigned i = 0; i < b->count; i++) {
            if (b->seat[i].hearts == hearts) {
                lc_badge(r, i);
            }
        }
    }
    lc_share_win(r, lc_leaders(r, ~0u));
    if (!r->rank) {
        lc_highlight(r, r->winner, "Last bounce", 20);
    }
}
#include "view.h"
LC_GAME(.id = "double_d_bounce", .state_size = sizeof(Bounce), .initialize = initialize,
        .bindings = bindings, .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE},
        .badge = "Lovable", .description = "Collect the most hearts.")
