#include <licornus/game.h>
#include "rules.h"

enum {
    CLICK = THROW,
    BANK = RECALL,
    CANCEL = GUARD,
    FIRST = LEFT,
    SECOND = RIGHT,
    REFERENCE = BOOST,
    REVEAL = SPRINT
};
static void bindings(const LcPregameContext *c, LcBindings *b) {
    (void)c;
    lc_bind(b, "pull", ACTION, LC_KEY_SPACE, 0);
    lc_bind(b, "pass", BANK, 'P', 0);
    lc_bind(b, "play", CLICK, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(b, "cancel", CANCEL, LC_KEY_MOUSE_RIGHT, 0);
    lc_bind(b, "first", FIRST, '1', 0);
    lc_bind(b, "second", SECOND, '2', 0);
    lc_bind(b, "reference", REFERENCE, 'H', 0);
    lc_bind(b, "reveal", REVEAL, LC_KEY_F8, 0);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Table *t = data;
    int n = r->count;
    *t = (Table){.end = LIMIT + TURN,
                 .n = n,
                 .alive = n,
                 .phase = DRAFT,
                 .until = TURN,
                 .holder = -1,
                 .previous = -1,
                 .forcedBy = -1,
                 .drag = -1,
                 .shotAt = -1000,
                 .lastDeath = -1000,
                 .dealt = -1000,
                 .cosmetic = r->seed ^ 0x53a19u,
                 .capacity = n < 6    ? 6
                             : n < 10 ? 8
                                      : 10};
    unsigned tie[LC_PLAYERS], seats = r->seed ^ 0x1b873593u;
    lc_shuffle(&r->seed, tie, n);
    lc_shuffle(&seats, t->order, n);
    for (int i = 0; i < n; i++) {
        if (r->practice) {
            t->order[i] = i;
        }
        t->p[t->order[i]].seat = i;
    }
    load(t, r);
    for (int i = 0; i < n; i++) {
        Player *p = &t->p[i];
        p->tie = tie[i];
        p->cards = 1;
        p->hand[0] = SKIP;
        p->offer[0] = deal(r, -1, false);
        p->offer[1] = deal(r, p->offer[0], false);
        if (i) {
            p->hand[p->cards++] = p->offer[i % 2];
        }
    }
    r->music = 1;
}
static void draft(Table *t, int choice) {
    t->p->hand[t->p->cards++] = t->p->offer[choice];
    t->holder = t->order[0];
    t->end = t->tick + LIMIT;
    phase(t, MOVE, 54);
}
static float hand_x(const Player *p, int i) { return 590 + (i - (p->cards - 1) * .5f) * 106; }
static int hover(const Table *t, LcPointer pointer) {
    for (int i = t->p->cards - 1; i >= 0; i--) {
        if (lc_over(pointer, hand_x(t->p, i), 562, 112, 158)) {
            return i;
        }
    }
    return -1;
}
static bool drop(LcPointer p) { return lc_over(p, 340, 158, 600, 330); }
static bool can_play(const Table *t, int i) {
    return t->p->hand[i] == FORCE || (!t->holder && t->phase == DECIDE);
}
static void input(Table *t, LcRound *r) {
    LcPointer pt = r->pointer;
    bool click = (r->pressed & CLICK) != 0;
    if (!r->inputActive) {
        t->drag = -1;
        return;
    }
    if (r->pressed & REVEAL) {
        t->debug = !t->debug;
    }
    if (t->p->eliminated || t->phase == FINISH || t->tick >= t->end) {
        return;
    }
    if (r->held & REFERENCE || r->pressed & CANCEL) {
        t->drag = -1;
        return;
    }
    if (click) {
        int hot = hover(t, pt);
        if (hot >= 0 && can_play(t, hot)) {
            t->drag = hot;
        }
    }
    if (t->drag >= 0) {
        if (r->released & CLICK) {
            int card = t->drag;
            t->drag = -1;
            if (drop(pt)) {
                play(t, r, 0, card);
            }
        }
        return;
    }
    if (t->phase != DECIDE || t->holder) {
        return;
    }
    if ((r->pressed & ACTION) || (click && lc_over(pt, 1010, 591, 117, 102))) {
        pull(t, r, -1);
    } else if ((r->pressed & BANK) || (click && lc_over(pt, 1139, 591, 120, 102))) {
        pass(t);
    }
}
static void step(void *data, LcRound *r) {
    Table *t = data;
    t->tick++;
    if (t->phase == DRAFT) {
        for (int k = 0; k < 2; k++) {
            if ((t->tick >= TURN && !k) ||
                (r->inputActive && !(r->held & REFERENCE) &&
                 ((r->pressed & (k ? SECOND : FIRST)) ||
                  ((r->pressed & CLICK) && lc_over(r->pointer, 359 + 294 * k, 167, 268, 414))))) {
                draft(t, k);
                break;
            }
        }
    } else {
        advance(t, r);
        if (t->tick < t->end) {
            input(t, r);
            for (int i = 1; i < t->n; i++) {
                bot(t, r, i);
            }
        }
    }
    r->music = t->phase == FINISH ? LC_MUSIC_SILENT : (t->phase != DRAFT && t->alive <= 3 ? 2 : 1);
}
#include "cabin.h"
#include "hud.h"
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Table *t = data;
    present(t, r, s);
    hud(t, r, &s->canvas);
}
LC_GAME(.id = "roulette", .state_size = sizeof(Table), .initialize = initialize, .bindings = bindings,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION, .timing = intro_timing, .draw = intro_draw},
        .badge = "Steady hand", .description = "Survive three consecutive pulls in one turn.")
