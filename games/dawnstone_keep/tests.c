#include <assert.h>
#define LC_ENTRY rules
#include "game.c"
int main(void) {
    Race race = {0};
    LcRound r = {.count = 2, .winner = -1, .dt = 1.f / 60};
    step(&race, &r);
    r.tick++;
    race.runner[0].distance = 14;
    race.signal = RED;
    r.held = ACTION;
    step(&race, &r);
    assert(race.runner[0].distance == 10 && race.runner[0].faults == 1);
    r.time = 1;
    r.tick++;
    race.signal = GREEN;
    race.runner[0].distance = 39.99f;
    step(&race, &r);
    assert(r.winner == 0 && !r.badges);
    return 0;
}
