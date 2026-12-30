#include <licornus/game.h>
typedef struct {
    const char *question, *answers[8];
} Prompt;
#include "prompts.h"

enum { KEY_ONE = 1 << 12, QUESTIONS = sizeof prompts / sizeof *prompts, GATES = 4 };
typedef struct {
    unsigned serial, topics[8], known, deck[QUESTIONS];
    int interest, streak, best, lastButton;
    float lock, reaction, decide;
    float x, y, stamina;
} Suitor;
typedef struct {
    Suitor seat[LC_PLAYERS];
    unsigned likes, variant, deckSeed;
    bool racing;
    float gap[GATES], photoTime;
    int finisher;
} Date;
static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind(b, "choose", THROW, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(b, "one", KEY_ONE, '1', 0);
    lc_bind(b, "two", KEY_ONE << 1, '2', 0);
    lc_bind(b, "three", KEY_ONE << 2, '3', 0);
    lc_bind(b, "four", KEY_ONE << 3, '4', 0);
    lc_bind_movement(b);
    lc_bind(b, "boost", ACTION, LC_KEY_SPACE, 0);
}
static LcRect choice_rect(int slot) {
    return (LcRect){414 + 416 * (slot % 2), 254 + 66 * (slot / 2), 406, 56};
}
static int hover(LcPointer p) {
    for (int i = 0; i < 4; ++i) {
        LcRect b = choice_rect(i);
        if (lc_over(p, b.x, b.y, b.w, b.h)) {
            return i;
        }
    }
    return -1;
}
static unsigned topic(const Suitor *s, int slot) { return s->topics[slot + (s->serial % 2) * 4]; }
static unsigned mask(const unsigned *v) {
    unsigned result = 0;
    for (int k = 0; k < 4; ++k) {
        result |= 1u << v[k];
    }
    return result;
}
static void deal(Date *d, LcRound *r, Suitor *s) {
    // The question order is shared, but progress and paired choices are private.
    if (s->serial % QUESTIONS == 0) {
        unsigned seed = d->deckSeed + s->serial;
        lc_shuffle(&seed, s->deck, QUESTIONS);
    }
    if (!(s->serial % 2)) {
        lc_shuffle(&r->seed, s->topics, 8);
        unsigned shared = mask(s->topics) & d->likes;
        if (!shared || shared == d->likes) {
            int a = lc_rand(r, 4), b = 4 + lc_rand(r, 4);
            unsigned swap = s->topics[a];
            s->topics[a] = s->topics[b];
            s->topics[b] = swap;
        }
    }
    s->lock = 0;
    s->lastButton = -1;
    s->decide = r->time + 1.35f + lc_rand(r, 210) * .01f;
}
static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Date *d = state;
    unsigned order[8];
    lc_shuffle(&r->seed, order, 8);
    d->likes = mask(order);
    d->variant = lc_rand(r, 4);
    d->deckSeed = r->seed;
    d->finisher = -1;
    r->music = d->variant == 0 ? 5 : d->variant == 3 ? 4 : 1 + lc_rand(r, 3);
    for (unsigned i = 0; i < r->count; i++) {
        deal(d, r, &d->seat[i]);
    }
}
static void start_race(Date *d, LcRound *r, unsigned qualifier) {
    d->racing = true;
    r->music = 6;
    unsigned order[LC_PLAYERS];
    lc_shuffle(&r->seed, order, r->count);
    for (unsigned i = 0; i < r->count; i++) {
        Suitor *s = &d->seat[i];
        s->stamina = 1;
        s->y = (order[i] + 1.f) / (1 + r->count);
        s->decide = r->time + .2f + lc_rand(r, 95) * .01f;
    }
    for (int j = 0; j < GATES; ++j) {
        d->gap[j] = .24f + lc_rand(r, 5201) * .0001f;
    }
    lc_highlight(r, qualifier, "Love at first sight", 55);
}
static void answer(Date *d, LcRound *r, unsigned i, int choice) {
    Suitor *s = &d->seat[i];
    if (s->lock || s->interest <= -50 || choice < 0 || choice > 3 || d->racing) {
        return;
    }
    unsigned bit = 1u << topic(s, choice);
    s->known |= bit;
    bool liked = d->likes & bit;
    if (i == 0) {
        char sound[12];
        snprintf(sound, sizeof sound, "%s%u", liked ? "happy" : "baka", 1 + lc_rand(r, 3));
        lc_sound(r, sound);
    }
    if (liked) {
        s->streak++;
        if (s->streak > s->best) {
            s->best = s->streak;
        }
        s->interest = lc_clamp(s->interest + (s->streak == 1 ? 10 : s->streak == 2 ? 15 : 20), -50, 100);
        s->reaction = r->time + .75f;
        if (s->interest >= 100) {
            start_race(d, r, i);
        } else {
            s->serial++;
            deal(d, r, s);
        }
    } else {
        s->interest = lc_clamp(s->interest - 20, -50, 100);
        s->streak = 0;
        s->lock = r->time + 2;
        s->lastButton = choice;
    }
}
static int decide(const Date *d, LcRound *r, unsigned i) {
    const Suitor *s = &d->seat[i];
    if (!i) {
        for (int k = 0; k < 4; k++) {
            if (r->pressed & (KEY_ONE << k)) {
                return k;
            }
        }
        return r->pressed & THROW ? hover(r->pointer) : -1;
    }
    if (r->time < s->decide) {
        return -1;
    }
    // Bots only know notebook entries they have already discovered.
    int choice = -1, best = 0;
    for (int j = 0; j < 4; ++j) {
        unsigned bit = 1u << topic(s, j);
        int value = lc_rand(r, 100) + 1;
        if (s->known & bit) {
            value += (d->likes & bit) ? 82 : -90;
        }
        if (value > best) {
            best = value;
            choice = j;
        }
    }
    return choice;
}
#include "race.h"
static void conclude(const Date *d, LcRound *r, int winner) {
    int best = 0;
    float progress[LC_PLAYERS];
    for (unsigned i = 0; i < r->count; ++i) {
        if (d->seat[i].best > best) {
            best = d->seat[i].best;
        }
    }
    for (unsigned i = 0; i < r->count; ++i) {
        const Suitor *s = d->seat + i;
        progress[i] = d->racing ? s->x : s->interest;
        lc_stat(r, i, 0, "Interest", "%d/100", s->interest);
        lc_stat(r, i, 1, "Best streak", "%d", s->best);
        if (d->racing) {
            lc_stat(r, i, 2, "Swim", "%.0f%%", 100 * lc_clamp(s->x / finish, 0, 1));
        }
        if (best && d->seat[i].best == best) {
            lc_badge(r, i);
        }
    }
    lc_highlight(r, winner,
                 winner < 0  ? "Everyone was eliminated"
                 : d->racing ? "Photo finish"
                             : "Highest interest",
                 95);
    lc_rank_progress(r, progress, winner);
    lc_win(r, winner);
}
static void step(void *state, LcRound *r) {
    Date *d = state;
    if (d->finisher >= 0) {
        if (r->time >= d->photoTime + 2.25f) {
            conclude(d, r, d->finisher);
        }
        return;
    }
    if (d->racing) {
        race_tick(d, r);
    } else {
        for (unsigned i = 0; i < r->count && !d->racing; ++i) {
            Suitor *s = &d->seat[i];
            if (s->interest <= -50) {
                continue;
            }
            if (s->lock) {
                if (r->time >= s->lock) {
                    s->serial++;
                    deal(d, r, s);
                }
            } else {
                answer(d, r, i, decide(d, r, i));
            }
        }
    }
    int leader = -2;
    float best = -51;
    for (unsigned i = 0; i < r->count; ++i) {
        const Suitor *s = &d->seat[i];
        float score = d->racing ? s->x : s->interest;
        if ((d->racing || s->interest > -50) && score > best) {
            best = score;
            leader = i;
        }
    }
    if (leader < 0 || (r->time >= 90 && d->finisher < 0)) {
        conclude(d, r, leader);
    }
}
#include "board.h"
LC_GAME(.id = "dating_sim", .state_size = sizeof(Date), .initialize = initialize, .bindings = bindings,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Best Streak",
        .description = "Give the most liked answers in a row.")
