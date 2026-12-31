#include <licornus/game.h>
typedef struct {
    int charges, taps;
    float next, press, think, trail[5];
} Player;
typedef struct {
    int target, hits, last;
    float interval, endTime;
    bool locked;
    unsigned screams[12];
    Player player[LC_PLAYERS];
} Counter;
static float door_at(unsigned order, unsigned count) { return (order - 1) * 3.f / fmaxf(1, count - 2); }
static void lock(Counter *c, LcRound *r) {
    c->locked = true;
    c->endTime = r->time;
    // Keep the shuffle independent of bot decisions.
    unsigned seed = r->seed;
    lc_shuffle(&seed, c->screams, 12);
    lc_sound(r, "door");
}
static void ending(const Counter *c, LcRound *r) {
    float age = r->time - c->endTime;
    for (unsigned j = 1; j < r->count; j++) {
        float t = age - door_at(j, r->count);
        if (j > 1 && lc_crossed(t, 0, r->dt)) {
            lc_sound(r, "door");
        }
        if (lc_crossed(t, .12f, r->dt)) {
            char cue[12];
            snprintf(cue, sizeof cue, "cry%u", c->screams[(j - 1) % 12]);
            lc_sound(r, cue);
        }
        if (lc_crossed(t, .79f, r->dt)) {
            lc_sound(r, "flame");
        }
    }
    if (lc_crossed(age, 5, r->dt)) {
        lc_sound(r, "cheer");
    }
}
static LcInput bot(const Player *p, float now) {
    return (LcInput){.pressed = now >= p->think ? ACTION : 0};
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    Counter *c = data;
    c->target = 5 * r->count + lc_rand(r, 10 * r->count + 1);
    c->interval = 15 / fmaxf(1, ceilf((float)c->target / r->count) - 3);
    for (unsigned i = 0; i < r->count; i++) {
        c->player[i] = (Player){.charges = 5, .press = -1, .think = .55f + .001f * lc_rand(r, 1200)};
    }
}
static void step(void *data, LcRound *r) {
    Counter *c = data;
    if (c->locked) {
        ending(c, r);
        if (r->time - c->endTime >= 10) {
            lc_win(r, c->last);
        }
        return;
    }
    if (r->time >= 60) {
        if (!c->hits) {
            lc_win(r, -2);
            return;
        }
        lock(c, r);
        lc_highlight(r, c->last, "Last press at the buzzer", 72);
        return;
    }
    unsigned start = lc_rand(r, r->count);
    for (unsigned j = 0; j < r->count; j++) {
        unsigned i = (start + j) % r->count;
        Player *p = &c->player[i];
        if (p->charges < 5 && r->time >= p->next) {
            p->charges++;
            p->next += c->interval;
        }
        LcInput input = lc_player_bot(r, i) ? bot(p, r->time) : lc_player_input(r, i);
        if (!(input.pressed & ACTION)) {
            continue;
        }
        p->think = r->time + .22f + lc_rand(r, 1100) * .001f;
        if (!p->charges || r->time - p->press < .075f) {
            continue;
        }
        if (p->charges-- == 5) {
            p->next = r->time + c->interval;
        }
        p->press = r->time;
        p->trail[p->taps % 5] = r->time;
        p->taps++;
        c->last = (int)i;
        lc_sound(r, "press");
        if (++c->hits == c->target) {
            if (p->taps == 1) {
                lc_badge(r, i);
            }
            lc_highlight(r, i, p->taps == 1 ? "One-tap wonder" : "The winning tap",
                         p->taps == 1 ? 100 : 65);
            lock(c, r);
            return;
        }
    }
}

#include "stage.h"

/* Rendering needs budgets and tap history; bot thinking stays on the authority. */
static const LcNetField round_fields[] = {
    LC_NET_FIELD(Counter, target, I32), LC_NET_FIELD(Counter, hits, I32),
    LC_NET_FIELD(Counter, last, I32), LC_NET_FIELD(Counter, interval, F32),
    LC_NET_FIELD(Counter, endTime, F32), LC_NET_FIELD(Counter, locked, BOOL)
};
static const LcNetField player_fields[] = {
    LC_NET_FIELD(Player, charges, I32), LC_NET_FIELD(Player, taps, I32),
    LC_NET_FIELD(Player, next, F32), LC_NET_FIELD(Player, press, F32),
    LC_NET_FIELD(Player, trail[0], F32), LC_NET_FIELD(Player, trail[1], F32),
    LC_NET_FIELD(Player, trail[2], F32), LC_NET_FIELD(Player, trail[3], F32),
    LC_NET_FIELD(Player, trail[4], F32)
};
static const LcNetGroup network_groups[] = {
    {.stride = sizeof(Counter), .count = 1, .fields = round_fields,
     .field_count = sizeof round_fields / sizeof *round_fields},
    {.offset = offsetof(Counter, player), .stride = sizeof(Player), .per_player = true,
     .fields = player_fields, .field_count = sizeof player_fields / sizeof *player_fields}
};

LC_GAME(.initialize = initialize, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION,
                      .state_size = sizeof(Counter),
                      .timing = intro_timing,
                      .begin = intro_begin,
                      .draw = intro_draw},
        .id = "quick_tap", .state_size = sizeof(Counter), .step = step, .draw = draw,
        .network = {.revision = 2, .actions = ACTION, .playable = true, .groups = network_groups,
                    .group_count = sizeof network_groups / sizeof *network_groups},
        .badge = "One-Tap Wonder", .description = "Win with your only accepted tap.")
