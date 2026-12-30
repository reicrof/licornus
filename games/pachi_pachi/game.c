#include <licornus/game.h>

typedef enum { SELECTING, REACTING, HOLDING, FINISHED } Phase;
typedef struct {
    unsigned voice, score, moves;
    float think, dropped;
    bool out;
} Seat;
typedef struct {
    Phase phase;
    Seat seats[LC_PLAYERS];
    int count, alive, turn, selector, choice, target, left, right, winner;
    float until, start;
} Table;

static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind(b, "left", LEFT, 'A', 0);
    lc_bind(b, "right", RIGHT, 'D', 0);
    lc_bind(b, "previous", AIM_LEFT, LC_KEY_LEFT, LC_KEY_UP);
    lc_bind(b, "next", AIM_RIGHT, LC_KEY_RIGHT, LC_KEY_DOWN);
    lc_bind(b, "send", ACTION, LC_KEY_SPACE, LC_KEY_ENTER);
}
static int neighbor(const Table *t, int p, int direction) {
    for (int i = 0; i < t->count; ++i) {
        p = (p + t->count + direction) % t->count;
        if (!t->seats[p].out) {
            return p;
        }
    }
    return -1;
}
static float window(const Table *t) { return fmaxf(2, 5 - .1f * (t->turn - 1)); }
static void think(Seat *s, LcRound *r) { s->think = r->time + .4f + .001f * lc_rand(r, 401); }
static void choose(Table *t, LcRound *r, int selector) {
    t->selector = selector;
    t->phase = SELECTING;
    t->target = t->left = t->right = -1;
    if (t->choice < 0 || t->seats[t->choice].out) {
        t->choice = neighbor(t, t->choice < 0 ? 0 : t->choice, 1);
    }
    ++t->turn;
    t->until = r->time + window(t);
    think(t->seats + selector, r);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Table *t = data;
    *t = (Table){.count = r->practice ? 4 : (int)r->count, .choice = -1, .winner = -1};
    t->alive = t->count;
    t->start = r->time;
    for (int i = 0; i < t->count; ++i) {
        t->seats[i].voice = 1 + lc_rand(r, 8);
    }
    choose(t, r, r->practice ? 0 : (int)lc_rand(r, t->count));
}
static void voice(LcRound *r, const Seat *s) {
    char id[24];
    snprintf(id, sizeof id, "pachi%u_%u", s->voice, s->moves + 1);
    lc_sound(r, id);
}
static void send(Table *t, LcRound *r, int target) {
    t->phase = REACTING;
    t->target = target;
    t->left = neighbor(t, target, -1);
    t->right = neighbor(t, target, 1);
    t->until = r->time + window(t);
    for (int i = 0; i < t->count; ++i) {
        t->seats[i].moves = 0;
    }
    voice(r, t->seats + t->selector);
    think(t->seats + t->left, r);
    think(t->seats + t->right, r);
}
static void drop(Table *t, LcRound *r, int i) {
    Seat *s = t->seats + i;
    if (s->out) {
        return;
    }
    s->out = true;
    s->dropped = r->time;
    --t->alive;
    lc_highlight(r, i, "Missed the pachi-pachi", 50 + t->turn);
    lc_sound(r, "door");
}
static bool waiting(const Table *t, int i) {
    return t->phase == REACTING && (i == t->left || i == t->right) && !t->seats[i].out &&
           t->seats[i].moves < 2;
}
static int away(const Table *t, int i) { return i == t->left ? -1 : 1; }
static int needed(const Table *t, int i) { return t->seats[i].moves ? -away(t, i) : away(t, i); }
static void react(Table *t, LcRound *r, int i, int direction) {
    Seat *s = t->seats + i;
    if (!waiting(t, i) || !direction) {
        return;
    }
    if (direction == needed(t, i)) {
        ++s->moves;
        ++s->score;
        voice(r, s);
    } else if (!s->moves || direction == 2) {
        drop(t, r, i);
    }
}
static void reveal(Table *t, LcRound *r) {
    unsigned top = 0, best = 0;
    int winner = -2;
    for (int i = 0; i < t->count; i++) {
        Seat *s = t->seats + i;
        if (s->score > top) {
            top = s->score;
        }
        if (s->out) {
            continue;
        }
        if (winner == -2 || s->score > best) {
            winner = i;
            best = s->score;
        } else if (s->score == best) {
            winner = -1;
        }
    }
    if (top) {
        for (int i = 0; i < t->count; i++) {
            if (t->seats[i].score == top) {
                lc_badge(r, i);
            }
        }
    }
    t->winner = winner < 0 ? -2 : winner;
    t->phase = FINISHED;
    t->until = r->time + 2.5f;
    lc_highlight(r, t->winner, winner < 0 ? "Tied hands" : "Top hands", 150);
}
static void turn(Table *t, LcRound *r) {
    if (t->phase == FINISHED) {
        if (r->time >= t->until) {
            lc_win(r, t->winner);
        }
        return;
    }
    if (r->time - t->start >= 120) {
        reveal(t, r);
        return;
    }
    if (t->phase == HOLDING) {
        if (r->time >= t->until) {
            choose(t, r, t->target);
        }
        return;
    }
    if (t->phase == SELECTING) {
        if (r->time >= t->until) {
            drop(t, r, t->selector);
            if (t->alive <= 1) {
                reveal(t, r);
            } else {
                choose(t, r, neighbor(t, t->selector, 1));
            }
        } else if (!t->selector) {
            int dir = !!(r->pressed & (RIGHT | AIM_RIGHT)) - !!(r->pressed & (LEFT | AIM_LEFT));
            if (dir) {
                t->choice = neighbor(t, t->choice, dir);
            }
            if (r->pressed & ACTION) {
                send(t, r, t->choice);
            }
        } else if (r->time >= t->seats[t->selector].think) {
            int target = t->selector;
            for (unsigned k = lc_rand(r, t->alive); k > 0; k--) {
                target = neighbor(t, target, 1);
            }
            send(t, r, target);
        }
        return;
    }
    for (int i = 0; i < t->count; i++) {
        if (waiting(t, i)) {
            Seat *s = t->seats + i;
            if (r->time >= t->until) {
                drop(t, r, i);
                continue;
            }
            if (!i) {
                unsigned keys = r->pressed & (LEFT | RIGHT);
                react(t, r, i, keys == (LEFT | RIGHT) ? 2 : keys == LEFT ? -1 : keys == RIGHT ? 1 : 0);
            } else if (r->time >= s->think) {
                think(s, r);
                bool mistake = !r->practice && lc_rand(r, 2) == 0;
                react(t, r, i, (mistake ? -1 : 1) * needed(t, i));
            }
        }
    }
    if (t->alive <= 1) {
        reveal(t, r);
    } else if (!waiting(t, t->left) && !waiting(t, t->right)) {
        t->phase = HOLDING;
        t->until = r->time + 1;
    }
}
static void step(void *data, LcRound *r) {
    Table *t = data;
    if (r->practice && t->seats[0].out && (r->pressed & ACTION)) {
        initialize(data, r, NULL);
        return;
    }
    turn(t, r);
    bool flame = false;
    for (int i = 0; i < t->count; ++i) {
        if (t->seats[i].out && lc_crossed(r->time - t->seats[i].dropped, .25f, r->dt)) {
            char id[16];
            snprintf(id, sizeof id, "cry%d", i);
            lc_sound(r, id);
            flame = true;
        }
    }
    if (flame) {
        lc_sound(r, "flame");
    }
}
#include "table.h"
LC_GAME(.id = "pachi_pachi", .state_size = sizeof(Table), .initialize = initialize, .step = step,
        .draw = draw, .bindings = bindings, .actor_capacity = 4, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION, .timing = intro_timing, .draw = intro_draw},
        .badge = "Top Hands", .description = "Earn the most correct hand movements.")
