#include "game.c"
#include <assert.h>
static void due(Table *t, LcRound *r) {
    t->tick = t->until;
    advance(t, r);
}
static void ready(Table *t, LcRound *r, int n) {
    *r = (LcRound){.practice = true, .count = n, .winner = -1, .seed = 1978, .inputActive = true};
    initialize(t, r, NULL);
    draft(t, 1);
    due(t, r);
    assert(t->p->cards == 2 && t->p->hand[0] == SKIP && t->phase == DECIDE && !t->holder);
}
static void give(Table *t, int seat, int k) {
    Player *p = t->p + seat;
    p->cards = 1;
    p->hand[0] = k;
}
static void opening(void) {
    for (int n = 2; n <= 12; n++) {
        for (int seed = 1; seed < 50; seed++) {
            Table t;
            LcRound r = {.count = n, .seed = seed};
            initialize(&t, &r, NULL);
            assert(t.capacity == (n < 6 ? 6 : n < 10 ? 8 : 10) && loaded(&t) == 1 + (n >= 10));
            for (int i = 0; i < n; i++) {
                Player *p = &t.p[i];
                assert(t.order[p->seat] == (unsigned)i);
                assert(p->offer[0] != p->offer[1] && p->offer[0] <= REVERSE && p->offer[1] <= REVERSE);
            }
            t.tick = 599;
            step(&t, &r);
            assert(t.p->hand[1] == t.p->offer[0] && t.until == 654 && t.end == 18600);
        }
    }
}
static void scoring(void) {
    Table t;
    LcRound r;
    ready(&t, &r, 4);
    assert(!pass(&t));
    t.live = 32;
    pull(&t, &r, -1);
    assert(t.used == 1 && t.p->pot == 10 && t.p->cards == 2);
    due(&t, &r);
    pull(&t, &r, -1);
    assert(t.used == 2 && t.p->pot == 30 && t.p->cards == 3);
    due(&t, &r);
    assert(pass(&t) && t.p->bank == 30 && t.holder == 1);
    due(&t, &r);
    give(&t, 1, REVERSE);
    assert(play(&t, &r, 1, 0) && t.holder == 0 && t.reversed);
    due(&t, &r);
    pull(&t, &r, -1);
    due(&t, &r);
    give(&t, 0, SKIP);
    assert(play(&t, &r, 0, 0) && t.p->bank == 30 && !t.p->pot && t.holder == 3);
    due(&t, &r);
    due(&t, &r);
    assert(t.phase == REACT && t.used == 4);
    due(&t, &r);
    due(&t, &r);
    assert(t.phase == TENSION && t.until - t.tick == 132);
    due(&t, &r);
    due(&t, &r);
    due(&t, &r);
    t.end = t.tick + 2;
    assert(t.phase == TENSION);
    t.tick += 3;
    advance(&t, &r);
    assert(t.phase == TENSION);
    due(&t, &r);
    assert(t.phase == FINISH && t.alive == 3 && t.winner == 0);
    due(&t, &r);
    assert(r.winner == 0 && r.place[3] == 4);
}
static void secrets(void) {
    Table t;
    LcRound r;
    ready(&t, &r, 6);
    t.live = 128;
    t.p[1].peek = true;
    t.p[2].super = true;
    give(&t, 0, DUMMY);
    assert(play(&t, &r, 0, 0));
    assert(loaded(&t) == 2 && t.p->fakes == 1 && nextDanger(&t, t.p + 1) && !t.p[2].super);
    give(&t, 0, SUPER);
    assert(play(&t, &r, 0, 0) && t.p->super && !nextDanger(&t, t.p));
    pull(&t, &r, -1);
    assert(!t.fatal && t.p->super && !t.p->fakes && !t.p[1].peek);
    due(&t, &r);
    give(&t, 0, LIVE);
    assert(play(&t, &r, 0, 0) && t.live == 130);
    give(&t, 0, SHUFFLE);
    assert(play(&t, &r, 0, 0) && loaded(&t) == 2 && !(t.live & 1) && !t.dummy);
    t.live = 254;
    give(&t, 0, DUMMY);
    t.tick += 41;
    assert(play(&t, &r, 0, 0) && !t.dummy && t.until == t.tick + TURN && !t.revealEnd);
    give(&t, 0, TAUNT);
    assert(play(&t, &r, 0, 0) && t.voice >= 1 && t.voice <= 16);
}
static void queue(void) {
    Table t;
    LcRound r;
    ready(&t, &r, 4);
    t.live = 1;
    give(&t, 2, FORCE);
    assert(play(&t, &r, 2, 0) && t.phase == TENSION && t.forcedBy == 2 && t.until == t.tick + 156);
    int deadline = t.until;
    assert(!play(&t, &r, 2, 0));
    give(&t, 0, FORCE);
    give(&t, 3, FORCE);
    give(&t, 1, FORCE);
    assert(play(&t, &r, 0, 0) && play(&t, &r, 3, 0) && t.queued == 2 && t.until == deadline);
    due(&t, &r);
    assert(t.fatal && t.p->eliminated);
    due(&t, &r);
    assert(t.phase == MOVE && t.holder == 1);
    assert(play(&t, &r, 1, 0));
    due(&t, &r);
    assert(t.phase == TENSION && t.forcedBy == 3 && t.queued == 1);
    t.live = 2;
    due(&t, &r);
    due(&t, &r);
    assert(t.phase == TENSION && t.forcedBy == 1 && t.queued == 0);
    due(&t, &r);
    assert(t.alive == 2);
    due(&t, &r);
    due(&t, &r);
    t.live = 1;
    pull(&t, &r, -1);
    assert(t.winner == 3 && r.place[2] == 2 && r.place[1] == 3 && r.place[0] == 4);
}
static void drag(void) {
    Table t;
    LcRound r;
    ready(&t, &r, 3);
    give(&t, 0, PEEK);
    for (int i = 0; i < 2; i++) {
        r.pointer = (LcPointer){.inside = true, .x = .51f, .y = .9f};
        r.pressed = CLICK;
        r.released = 0;
        input(&t, &r);
        assert(t.drag == 0);
        r.pressed = 0;
        r.released = CLICK;
        r.pointer.y = (i ? 158.f : 157.f) / 720.f;
        input(&t, &r);
        assert(t.drag == -1 && t.p->cards == 1 - i && t.p->peek == i);
    }
}
static void rounds(void) {
    static LcScene scene;
    for (unsigned n = 2; n <= 12; n++) {
        Table t;
        LcRound r = {.seed = 719 * n, .count = n, .winner = -1};
        initialize(&t, &r, NULL);
        for (int k = 0; k < 19600 && r.winner < 0; k++) {
            if (!(k % 130)) {
                memset(&scene, 0, sizeof scene);
                draw(&t, &r, &scene);
                assert(scene.canvas.count < 256 && scene.props < 128 && scene.boxes < 768);
            }
            if (k == 740) {
                LcRound saved = r;
                Table prior = t;
                for (int j = 0; j < 360; j++) {
                    step(&prior, &saved);
                    step(&t, &r);
                }
                assert(!memcmp(&t, &prior, sizeof t));
            }
            r.tick++;
            r.sound[0] = 0;
            step(&t, &r);
        }
        assert(r.winner >= 0 && r.place[r.winner] == 1 && !t.p[r.winner].eliminated);
    }
}
static void artwork(void) {
    Table t;
    LcRound r;
    ready(&t, &r, 6);
    LcScene s = {0};
    present(&t, &r, &s);
    bool attached = false;
    for (unsigned i = 0; i < s.props; i++) {
        if (!strcmp(s.prop[i].name, "gun")) {
            attached = s.mount[i].seat == 1 && !strcmp(s.mount[i].joint, "LeftHand");
        }
    }
    assert(attached);
    t.live = 1;
    fire(&t, &r);
    assert(t.fatal && chamber(&t) == 0);
    t.tick += 10;
    assert(chamber(&t) > .4f && chamber(&t) < .55f);
    t.tick += 11;
    assert(chamber(&t) == 1);
    LcCanvas c = {0};
    card(&c, REVERSE, 0, 0, 100);
    assert(c.images && !strcmp(c.strings, "skip"));
}
int main(void) {
    artwork();
    opening();
    scoring();
    secrets();
    queue();
    drag();
    rounds();
    return 0;
}
