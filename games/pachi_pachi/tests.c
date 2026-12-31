#include "game.c"
#include <assert.h>

int main(void) {
    LcRound r = {.seed = 37, .count = 4, .dt = 1.f / 60, .practice = true, .winner = -1};
    Table t;
    initialize(&t, &r, NULL);
    assert(t.choice == 1 && t.alive == 4 && window(&t) == 5);
    r.pressed = AIM_LEFT | ACTION;
    step(&t, &r);
    assert(t.target == 0 && t.left == 3 && t.right == 1 && !waiting(&t, 0));
    react(&t, &r, 3, -1);
    react(&t, &r, 3, -1);
    assert(t.seats[3].score == 1 && waiting(&t, 3));
    react(&t, &r, 3, 1);
    react(&t, &r, 1, 1);
    react(&t, &r, 1, -1);
    r.pressed = 0;
    step(&t, &r);
    assert(t.phase == HOLDING && t.until == 1);
    r.time = 1;
    step(&t, &r);
    assert(t.phase == SELECTING && fabsf(window(&t) - 4.9f) < .0001f);
    t.turn = 100;
    assert(window(&t) == 2);
    drop(&t, &r, 1);
    drop(&t, &r, 3);
    assert(neighbor(&t, 0, 1) == 2 && neighbor(&t, 0, -1) == 2);
    send(&t, &r, 2);
    assert(t.left == 0 && t.right == 0);
    r.pressed = LEFT;
    step(&t, &r);
    assert(t.seats->score == 1);
    r.pressed = RIGHT | LEFT;
    step(&t, &r);
    assert(t.seats->out && t.winner == 2);
    r.pressed = ACTION;
    step(&t, &r);
    assert(t.alive == 4 && t.selector == 0);
    r.pressed = 0;
    r.time = t.until;
    step(&t, &r);
    assert(t.seats[0].out && t.selector == 1);
    send(&t, &r, 2);
    r.time = t.until;
    step(&t, &r);
    assert(t.winner == 2 && t.alive == 1);
    initialize(&t, &r, NULL);
    r.time = 120;
    step(&t, &r);
    assert(t.phase != FINISHED);
    initialize(&t, &r, NULL);
    r.time += 120;
    step(&t, &r);
    assert(t.winner == -2);
    initialize(&t, &r, NULL);
    t.seats[1].score = 2;
    r.time += 120;
    step(&t, &r);
    assert(t.winner == 1 && (r.badges & 2));
    for (unsigned count = 3; count <= 12; count++) {
        r = (LcRound){.count = count, .seed = count * 7, .dt = 1.f / 60, .winner = -1};
        initialize(&t, &r, NULL);
        while (r.time < 124 && r.winner == -1) {
            r.time = ++r.tick * r.dt;
            r.sound[0] = 0;
            r.pressed = waiting(&t, 0) ? (needed(&t, 0) == 1 ? RIGHT : LEFT) : ACTION;
            step(&t, &r);
        }
        assert(!t.seats->out && r.winner == 0);
    }
    puts("Selection, both roles, input order, practice, ramp, deadline and perfect rounds passed");
}
