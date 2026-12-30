#pragma once
enum { DRAFT, MOVE, DECIDE, TENSION, REACT, FINISH };
enum { PEEK, SKIP, LIVE, DUMMY, FORCE, SHUFFLE, SUPER, REVERSE, TAUNT, AMMO };
enum { MAX_HAND = 5, TURN = 600, LIMIT = 18000, QUEUE = MAX_HAND * LC_PLAYERS };
typedef struct {
    int hand[MAX_HAND], cards, offer[2], seat, tie;
    int streak, safe, pot, bank, shots, peeks, added, played, eliminated, death, nextBot;
    unsigned fakes;
    bool peek, super, lost;
} Player;
typedef struct {
    Player p[LC_PLAYERS];
    unsigned order[LC_PLAYERS], live, dummy, cosmetic;
    int n, alive, phase, start, until, tick, end, holder, previous, capacity, used, winner;
    int queue[QUEUE], queued, reveal, from, revealEnd, drag, dealt;
    int forcedBy, lastDeath, shotAt, voice, shuffleAt;
    bool reversed, fatal, debug;
} Table;
// Advance exactly one chamber over Unity's 350 ms interval. A fatal shot
// leaves used unchanged while the reaction is being shown.
static float chamber(const Table *t) {
    float angle = t->used + t->fatal;
    if (t->phase == REACT) {
        angle -= 1 - lc_smooth((t->tick - t->shotAt) / 21.f);
    }
    if (t->shuffleAt && t->tick - t->shuffleAt < 36) {
        angle += t->capacity * lc_smooth((t->tick - t->shuffleAt) / 36.f);
    }
    return angle;
}
static unsigned unspent(const Table *t) { return ((1u << t->capacity) - 1) & ~((1u << t->used) - 1); }
static unsigned occupied(const Table *t) { return (t->live | t->dummy) & unspent(t); }
static int loaded(const Table *t) {
    int count = 0;
    for (unsigned m = occupied(t); m; m &= m - 1) {
        count++;
    }
    return count;
}
static bool nextDanger(const Table *t, const Player *p) {
    return (p->peek || p->super) && (occupied(t) & ~p->fakes & (1u << t->used));
}
static void forget(Table *t, bool shuffle, bool insertion) {
    for (int i = 0; i < t->n; i++) {
        Player *p = t->p + i;
        if (!insertion) {
            p->peek = false;
        }
        if (shuffle || insertion) {
            p->super = false;
        }
        p->fakes = shuffle ? 0 : p->fakes & t->dummy & unspent(t);
    }
}
static void load(Table *t, LcRound *r) {
    t->used = 0;
    t->dummy = 0;
    int k = lc_rand(r, t->capacity);
    t->live = 1u << k;
    if (t->capacity == 10) {
        int b = lc_rand(r, 9);
        t->live |= 1u << (b + (b >= k));
    }
    forget(t, true, false);
}
static int deal(LcRound *r, int exclude, bool earned) {
    if (earned && lc_rand(r, 5) < 3) {
        return TAUNT;
    }
    int total = 0;
    for (int i = 0; i <= REVERSE; i++) {
        if (i != exclude) {
            total += i == SUPER ? 7 : 19;
        }
    }
    int k = lc_rand(r, total);
    for (int i = 0; i <= REVERSE; i++) {
        if (i != exclude && (k -= i == SUPER ? 7 : 19) < 0) {
            return i;
        }
    }
    return SKIP;
}
static bool higher(const Player *a, const Player *b) {
    if (!!a->eliminated != !!b->eliminated) {
        return !a->eliminated;
    }
    if (a->eliminated) {
        return a->eliminated > b->eliminated;
    }
    if (a->bank != b->bank) {
        return a->bank > b->bank;
    }
    if (a->safe != b->safe) {
        return a->safe > b->safe;
    }
    return a->tie < b->tie;
}
static void phase(Table *t, int mode, int length) {
    t->phase = mode;
    t->start = t->tick;
    t->until = t->tick + length;
    if (t->drag >= 0 && t->p->hand[t->drag] != FORCE) {
        t->drag = -1;
    }
}
static void rank(Table *t, LcRound *r) {
    t->queued = 0;
    t->drag = -1;
    t->revealEnd = 0;
    for (int i = 0; i < t->n; i++) {
        Player *p = t->p + i;
        if (!p->eliminated) {
            p->bank += p->pot;
        }
        p->pot = p->streak = 0;
    }
    for (int i = 0; i < t->n; i++) {
        Player *p = t->p + i;
        int place = 1;
        for (int j = 0; j < t->n; j++) {
            place += higher(t->p + j, p);
        }
        if (place == 1) {
            t->winner = i;
        }
        lc_place(r, i, place);
        lc_stat(r, i, 0, "Points", "%d", p->bank);
        lc_stat(r, i, 1, "Pulls", "%d", p->shots);
        lc_stat(r, i, 2, "Safe", "%d", p->safe);
        lc_stat(r, i, 3, "Ammo / peeks", "%d / %d", p->added, p->peeks);
    }
    lc_highlight(r, t->winner, "Last call", 62);
    phase(t, FINISH, t->alive == 1 ? 396 : 180);
}
static void transfer(Table *t) {
    int seat = t->p[t->holder].seat;
    t->previous = t->holder;
    do {
        seat = (seat + (t->reversed ? t->n - 1 : 1)) % t->n;
        t->holder = t->order[seat];
    } while (t->p[t->holder].eliminated);
    t->fatal = false;
    phase(t, MOVE, 120);
}
static bool pass(Table *t) {
    Player *p = t->p + t->holder;
    if (t->phase != DECIDE || !p->streak) {
        return false;
    }
    p->bank += p->pot;
    p->pot = p->streak = 0;
    transfer(t);
    return true;
}
static void fire(Table *t, LcRound *r) {
    Player *p = t->p + t->holder;
    p->shots++;
    t->fatal = (t->live & (1u << t->used)) != 0;
    t->shotAt = t->tick;
    if (t->fatal) {
        t->lastDeath = t->tick;
        p->death = t->tick;
        p->eliminated = t->n - (--t->alive);
        p->lost = lc_draw(&t->cosmetic, 10) == 0;
        p->pot = p->streak = p->cards = 0;
        if (!t->holder) {
            t->drag = -1;
        }
        lc_sound(r, "shot");
        if (p->lost) {
            lc_sound(r, "hs");
        }
        lc_highlight(r, t->forcedBy >= 0 ? t->forcedBy : t->holder,
                     t->forcedBy >= 0 ? "Forced pull" : "Last chamber", t->forcedBy >= 0 ? 95 : 79);
    } else {
        t->used++;
        p->safe++;
        p->pot += 10 * ++p->streak;
        if (p->streak >= 2 && p->cards < MAX_HAND) {
            p->hand[p->cards++] = deal(r, -1, true);
            if (!t->holder) {
                t->dealt = t->tick;
            }
        }
        if (p->streak >= 3) {
            lc_badge(r, t->holder);
        }
        lc_sound(r, lc_draw(&t->cosmetic, 2) ? "dry_1" : "dry_2");
        lc_highlight(r, t->holder, "Safe click", 40 + 10 * p->streak);
    }
    forget(t, false, false);
    phase(t, REACT, t->fatal ? 72 : 48);
    if (t->alive == 1) {
        rank(t, r);
    }
}
static void pull(Table *t, LcRound *r, int by) {
    t->forcedBy = by;
    if (by >= 0 || 2 * (t->capacity - t->used) < t->capacity) {
        forget(t, false, false);
        phase(t, TENSION, by >= 0 ? 156 : 132);
        if (by < 0) {
            lc_sound(r, "pre_pull");
        }
    } else {
        fire(t, r);
    }
}
static void start_queue(Table *t, LcRound *r) {
    while (t->queued && t->phase == DECIDE) {
        int by = t->queue[0];
        memmove(t->queue, t->queue + 1, --t->queued * sizeof(int));
        if (!t->p[by].eliminated) {
            t->revealEnd = 0;
            pull(t, r, by);
        }
    }
}
static void voice(Table *t, LcRound *r) {
    char cue[16];
    t->voice = 1 + lc_draw(&t->cosmetic, 16);
    snprintf(cue, sizeof cue, "tkov_%d", t->voice);
    lc_sound(r, cue);
}
static bool play(Table *t, LcRound *r, int seat, int index) {
    Player *p = t->p + seat;
    if (t->phase == DRAFT || t->phase == FINISH || t->tick >= t->end || p->eliminated || index < 0 ||
        index >= p->cards) {
        return false;
    }
    int kind = p->hand[index];
    if (kind == FORCE ? t->queued == QUEUE : (seat != t->holder || t->phase != DECIDE)) {
        return false;
    }
    p->played++;
    for (int k = index + 1; k < p->cards; k++) {
        p->hand[k - 1] = p->hand[k];
    }
    p->cards--;
    if (!seat) {
        t->drag = -1;
    }
    if (kind == FORCE) {
        t->queue[t->queued++] = seat;
        start_queue(t, r);
        return true;
    }
    t->until = t->tick + TURN;
    t->from = seat;
    t->reveal = kind;
    t->revealEnd = t->tick + (seat ? 156 : 66);
    switch (kind) {
    case PEEK:
        p->peek = true;
        p->peeks++;
        break;
    case SUPER:
        p->super = true;
        p->peeks++;
        break;
    case SKIP:
    case REVERSE:
        if (kind == REVERSE) {
            t->reversed = !t->reversed;
        }
        p->streak = p->pot = 0;
        transfer(t);
        break;
    case LIVE:
    case DUMMY: {
        unsigned freeSlots = unspent(t) & ~occupied(t);
        if (!freeSlots) {
            t->revealEnd = 0;
            break;
        }
        unsigned slot = freeSlots & -freeSlots;
        if (kind == LIVE) {
            t->live |= slot;
        } else {
            t->dummy |= slot;
            p->fakes |= slot;
        }
        p->added++;
        t->reveal = AMMO;
        forget(t, false, true);
        lc_sound(r, "add");
        break;
    }
    case SHUFFLE: {
        t->shuffleAt = t->tick;
        unsigned order[10], live = 0, dummy = 0;
        lc_shuffle(&r->seed, order, t->capacity - t->used);
        for (int i = t->used; i < t->capacity; i++) {
            unsigned bit = 1u << (t->used + order[i - t->used]);
            if (t->live & (1u << i)) {
                live |= bit;
            }
            if (t->dummy & (1u << i)) {
                dummy |= bit;
            }
        }
        t->live = live;
        t->dummy = dummy;
        forget(t, true, false);
        lc_sound(r, lc_draw(&t->cosmetic, 2) ? "spin" : "spin_2");
        break;
    }
    case TAUNT:
        voice(t, r);
        break;
    }
    return true;
}
static void bot(Table *t, LcRound *r, int seat) {
    Player *p = t->p + seat;
    if (t->tick < p->nextBot || p->eliminated) {
        return;
    }
    p->nextBot = t->tick + 39 + lc_rand(r, 67);
    if (t->phase != DECIDE) {
        return;
    }
    int playable[MAX_HAND], n = 0;
    bool own = seat == t->holder;
    for (int k = 0; k < p->cards; k++) {
        bool force = p->hand[k] == FORCE;
        if ((force || own) && (!force || t->holder || t->tick - t->start >= 300)) {
            playable[n++] = k;
        }
    }
    if (n && lc_rand(r, 100) < (own ? 65u : 20u)) {
        play(t, r, seat, playable[lc_rand(r, n)]);
    } else if (own) {
        if (p->streak && (nextDanger(t, p) || p->streak > seat % 3 || lc_rand(r, 100) < 15)) {
            pass(t);
        } else {
            pull(t, r, -1);
        }
    }
}
static void advance(Table *t, LcRound *r) {
    int age = t->tick - t->start;
    if (t->phase == FINISH) {
        if (t->alive == 1 && (age == 156 || age == 262)) {
            voice(t, r);
        }
        if (t->tick >= t->until) {
            lc_win(r, t->winner);
        }
        return;
    }
    // Align the tail of the 128-tick supplied clip to the forced shot,
    // including a commitment that carries past the five-minute deadline.
    if (t->phase == TENSION && t->forcedBy >= 0 && age == 28) {
        lc_sound(r, "pre_pull");
    }
    if (t->tick >= t->end) {
        if (t->phase == TENSION) {
            if (t->tick < t->until) {
                return;
            }
            fire(t, r);
        }
        if (t->phase != FINISH) {
            rank(t, r);
        }
        return;
    }
    if (t->phase == MOVE && t->previous >= 0 && age == 24) {
        lc_sound(r, "gun_slide");
    }
    if (t->tick < t->until) {
        return;
    }
    switch (t->phase) {
    case DECIDE:
        pull(t, r, -1);
        return;
    case TENSION:
        fire(t, r);
        return;
    case REACT:
        if (t->fatal || t->used == t->capacity) {
            load(t, r);
            lc_sound(r, "reload");
        }
        if (t->fatal) {
            transfer(t);
            return;
        }
        break;
    }
    phase(t, DECIDE, TURN);
    start_queue(t, r);
    if (t->phase == DECIDE) {
        lc_sound(r, "revolvercock");
    }
}
