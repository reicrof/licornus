#include <licornus/game.h>
typedef struct {
    // At most 15 * LC_PLAYERS taps, and five charges per seat.
    uint8_t charges;
    uint16_t taps, sequence, streak, best;
    float next, press, think, trail[5];
} Player;
typedef struct {
    uint16_t target, hits, contacts;
    uint8_t last, capOwner;
    float interval, endTime, reveal;
    bool locked;
    unsigned screams[12];
    Player player[LC_PLAYERS];
} Counter;
static const float strike = .035f, pressDuration = .075f, doorDuration = .25f, fallDuration = .85f;
static float door_at(unsigned order, unsigned count) { return (order - 1) * 3.f / fmaxf(1, count - 2); }
static void lock(Counter *c, LcRound *r) {
    c->locked = true;
    c->endTime = r->time;
    // Keep the shuffle independent of bot decisions.
    unsigned seed = r->seed;
    lc_shuffle(&seed, c->screams, 12);
    // Actual durations of the imported mono cries. The short two-player
    // ending has only one fall. A long last scream delays the winner reveal.
    static const float lengths[] = {0.8402917f, 0.6302083f, 0.7002292f, 0.8400000f, 0.9100000f, 1.0500000f,
                                    1.3300000f, 0.8400000f, 0.6848542f, 1.2798125f, 1.5930000f, 1.6658750f};
    for (unsigned j = 1; j < r->count; ++j) {
        float finish =
            door_at(j, r->count) + doorDuration + fmaxf(fallDuration, lengths[c->screams[(j - 1) % 12]]);
        c->reveal = fmaxf(c->reveal, finish);
    }
    lc_sound(r, "door");
}
static void ending(const Counter *c, LcRound *r) {
    float age = r->time - c->endTime;
    for (unsigned j = 1; j < r->count; j++) {
        float t = age - door_at(j, r->count);
        if (j > 1 && lc_crossed(t, 0, r->dt)) {
            lc_sound(r, "door");
        }
        if (lc_crossed(t, doorDuration, r->dt)) {
            char cue[12];
            snprintf(cue, sizeof cue, "cry%u", c->screams[(j - 1) % 12]);
            lc_sound(r, cue);
        }
        if (lc_crossed(t, doorDuration + fallDuration, r->dt)) {
            lc_sound(r, "flame");
        }
    }
    if (lc_crossed(age, c->reveal, r->dt)) {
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
static void statistics(const void *state, LcRound *r) {
    const Counter *c = state;
    for (unsigned i = 0; i < r->count; ++i) {
        const Player *p = c->player + i;
        lc_stat(r, i, 0, "Taps landed", "%d", p->taps);
        lc_stat(r, i, 1, "Share", "%.1f%%", c->hits ? 100.0 * p->taps / c->hits : 0);
        lc_stat(r, i, 2, "Final tap", "%d / %d", p->sequence, c->target);
        lc_stat(r, i, 3, "Best streak", "%d", p->best);
    }
}
static void results(const Counter *c, LcRound *r) {
    statistics(c, r);
    // Only the decisive tap wins. Total taps do not determine placement.
    lc_win(r, c->hits ? c->last : -2);
}
static void step(void *data, LcRound *r) {
    Counter *c = data;
    // Let the decisive strike reach the button even after input locks.
    for (unsigned i = 0; i < r->count; ++i) {
        const Player *p = c->player + i;
        if (p->taps && lc_crossed(r->time - p->press, strike, r->dt)) {
            // Arbitration can visit seats in any order, including simultaneous presses.
            if (p->sequence > c->contacts) {
                c->contacts = p->sequence;
                c->capOwner = i + 1;
            }
            lc_sound(r, "press");
        }
    }
    if (c->locked) {
        ending(c, r);
        if (r->time - c->endTime >= c->reveal + 5) {
            results(c, r);
        }
        return;
    }
    if (r->time >= 60) {
        if (!c->hits) {
            results(c, r);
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
        while (p->charges < 5 && r->time >= p->next) {
            p->charges = p->charges + 1;
            p->next += c->interval;
        }
        LcInput input = lc_player_bot(r, i) ? bot(p, r->time) : lc_player_input(r, i);
        if (!(input.pressed & ACTION)) {
            continue;
        }
        p->think = r->time + .22f + lc_rand(r, 1100) * .001f;
        if (!p->charges || r->time - p->press < pressDuration) {
            continue;
        }
        if (p->charges == 5) {
            p->next = r->time + c->interval;
        }
        p->charges = p->charges - 1;
        p->press = r->time;
        p->trail[p->taps % 5] = r->time;
        p->taps = p->taps + 1;
        p->streak = p->sequence == c->hits ? p->streak + 1 : 1;
        if (p->streak > p->best) {
            p->best = p->streak;
        }
        c->last = (int)i;
        c->hits = c->hits + 1;
        p->sequence = c->hits;
        if (c->hits == c->target) {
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
    LC_NET_FIELD(Counter, target, U16), LC_NET_FIELD(Counter, hits, U16),
    LC_NET_FIELD(Counter, last, U8), LC_NET_FIELD(Counter, capOwner, U8), LC_NET_FIELD(Counter, reveal, F32),
    LC_NET_FIELD(Counter, interval, F32),
    LC_NET_FIELD(Counter, endTime, F32), LC_NET_FIELD(Counter, locked, BOOL)
};
static const LcNetField player_fields[] = {
    LC_NET_FIELD(Player, charges, U8), LC_NET_FIELD(Player, taps, U16),
    LC_NET_FIELD(Player, sequence, U16), LC_NET_FIELD(Player, best, U16),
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
        .network = {.revision = 3, .guest_stats = statistics, .actions = ACTION, .playable = true, .groups = network_groups,
                    .group_count = sizeof network_groups / sizeof *network_groups},
        .badge = "One-Tap Wonder", .description = "Win with your only accepted tap.")
