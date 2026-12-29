#include <assert.h>
#define LC_ENTRY rules
#include "game.c"
int main(void) {
    Counter counter = {0};
    LcRound r = {.count = 2, .seed = 103, .winner = -1, .dt = 1.f / 60};
    step(&counter, &r);
    assert(counter.target >= 10 && counter.target <= 30);
    Player *p = counter.player;
    p[1].think = 100;
    r.pressed = ACTION;
    for (int k = 0; k < 6; k++) {
        r.tick++;
        r.time = .1f * k;
        step(&counter, &r);
    }
    assert(counter.hits == 5 && p->charges == 0);
    r.time = p->next;
    r.tick++;
    step(&counter, &r);
    assert(counter.hits == 6 && p->charges == 0);
    counter.hits = counter.target - 1;
    p->charges = 1;
    p->taps = 0;
    r.time += .2f;
    r.tick++;
    step(&counter, &r);
    assert(r.winner == 0 && r.badges == 1 && r.rank == 100);
    LcScene scene = {0};
    draw(&counter, &r, &scene);
    assert(!strcmp(scene.face[0], "focused") && !*scene.face[1]);
    LcScene replay = scene;
    lc_face(&scene, 0, NULL);
    assert(!*scene.face[0] && !strcmp(replay.face[0], "focused"));
    assert(!rules(&(LcHost){.api = LC_API, .size = sizeof(LcHost), .sceneSize = sizeof(LcScene) - 1}));
    assert(rules(&(LcHost){.api = LC_API, .size = sizeof(LcHost), .sceneSize = sizeof(LcScene)}));
    lc_win(&r, 1);
    assert(r.winner == 0);
    return 0;
}
