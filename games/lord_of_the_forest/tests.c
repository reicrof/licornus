#include "game.c"
#include <assert.h>
static LcRound round_start(Forest *g, unsigned n) {
    LcRound r = {.count = n, .dt = 1.f / 60, .seed = 2026, .winner = -1, .inputActive = true};
    initialize(g, &r, NULL);
    return r;
}
int main(void) {
    Forest g;
    LcRound r = round_start(&g, 2);
    Bird *a = g.bird, *b = a + 1;
    Command c[LC_PLAYERS] = {0};
    a->at = (LcXZ){0};
    b->at = (LcXZ){0, -1};
    assert(peck(&g, 2, 0) == 1);
    b->at.z = 1;
    assert(peck(&g, 2, 0) < 0);
    a->at.z = -1.23f;
    b->at.z = -2.58f;
    assert(peck(&g, 2, 0) < 0);
    a->at.z = 0;
    b->at.z = -1;
    b->y = 1.5f;
    assert(peck(&g, 2, 0) < 0);
    b->y = 0;
    a->hp = b->hp = 1;
    c[0] = c[1] = (Command){.click = true, .seed = -1};
    resolve(&g, &r, c);
    assert(r.winner == 0 && !a->hp && !b->hp && a->kills == 1 && b->damage == 1);
    r = round_start(&g, 2);
    a->at = (LcXZ){0};
    b->at = (LcXZ){0, -1};
    a->hp = 4;
    g.seed[0].at = (LcXZ){0, -.6f};
    c[0] = (Command){.click = true, .seed = 0};
    c[1] = (Command){0};
    resolve(&g, &r, c);
    assert(a->meal == 45 && !a->attempts);
    c[0].click = false;
    for (int i = 0; i < 44; i++) {
        resolve(&g, &r, c);
    }
    assert(a->meal == 1);
    c[1] = (Command){.click = true, .seed = -1};
    resolve(&g, &r, c);
    assert(a->hp == 3 && a->meal == 45 && b->interrupts == 1);
    c[1].click = false;
    for (int i = 0; i < 45; i++) {
        resolve(&g, &r, c);
    }
    assert(a->hp == 4 && a->meals == 1 && !g.seed[0].present);
    r = round_start(&g, 2);
    a->at = (LcXZ){0};
    b->at = (LcXZ){.9f, 0};
    a->y = .25f;
    a->flight = 60;
    b->meal = 1;
    b->hp = 3;
    c[0] = (Command){.dive = true, .goal = {0}};
    resolve(&g, &r, c);
    assert(!a->flight && a->charge == 150 && b->hp == 3 && !b->meal && b->knock == 12 && a->shoves == 1);
    c[0] = (Command){0};
    for (int i = 0; i < 12; i++) {
        resolve(&g, &r, c);
    }
    assert(fabsf(b->at.x - 2.5f) < .001f);
    r = round_start(&g, 2);
    r.aimX = LC_PI / 2;
    r.held = BOOST | RIGHT;
    Command diagonal = control(&g, &r);
    assert(fabsf(diagonal.move.x - .70710678f) < .0001f && fabsf(diagonal.move.z - .70710678f) < .0001f);
    r.aimX = 0;
    r.held = ACTION;
    for (int i = 0; i < 40; i++) {
        step(&g, &r);
    }
    assert(a->flight > 0 && a->y == 1.8f);
    r.held |= THROW;
    r.pressed = THROW;
    step(&g, &r);
    r.pressed = 0;
    for (int i = 0; i < 11; i++) {
        step(&g, &r);
    }
    assert(g.hold >= 11);
    r.released = THROW;
    r.held = ACTION;
    r.aimX = LC_PI / 2;
    step(&g, &r);
    assert(a->slam && !a->attempts);
    for (int i = 0; i < 400; i++) {
        step(&g, &r);
    }
    assert(!a->flight && a->latched);
    r = round_start(&g, 3);
    r.practice = true;
    initialize(&g, &r, NULL);
    assert(lc_dist(g.bird[0].at, g.bird[1].at) < 1.35f);
    for (; r.tick < 240; r.tick++) {
        step(&g, &r);
    }
    assert(r.winner == -1);
    for (unsigned n = 2; n <= LC_PLAYERS; n++) {
        r = round_start(&g, n);
        for (unsigned i = 0; i < g.cap; i++) {
            Seed s = g.seed[i];
            float d = lc_dist(g.obstacle[s.tree].center, s.at);
            assert(s.present && d >= .999f && d <= 2.051f);
        }
        for (; r.tick < 5400 && r.winner == -1; r.tick++) {
            r.sound[0] = 0;
            r.time = r.tick * r.dt;
            step(&g, &r);
            for (unsigned i = 0; i < n; i++) {
                assert(g.bird[i].hp >= 0 && g.bird[i].hp <= 5 &&
                       open_at(&g, g.bird[i].at, g.bird[i].y, .279f));
            }
        }
        assert(r.winner >= 0 && r.rank > 0 && r.pointMask == (1u << n) - 1);
        printf("Forest %u players, %u ticks, %d damage\n", n, r.tick, g.bird[r.winner].damage);
    }
}
