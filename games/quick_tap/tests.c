#include <assert.h>
#define LC_ENTRY rules
#include "game.c"
int main(void) {
    enum { LAST_PLAYER = LC_PLAYERS - 1 };
    /* A remote human in the highest slot follows exactly the local rules. */
    Counter remote = {0};
    LcRound online = {.count = LC_PLAYERS, .routedInputs = true, .humans = (1u << LC_PLAYERS) - 1,
                      .seed = 31, .winner = -1, .dt = 1.f / 60};
    initialize(&remote, &online, &(LcPregameContext){0});
    online.inputs[LAST_PLAYER] = (LcInput){.active = true, .pressed = ACTION};
    step(&remote, &online);
    assert(remote.hits == 1 && remote.last == LAST_PLAYER && remote.player[LAST_PLAYER].charges == 4);
    for (unsigned i = 0; i < LAST_PLAYER; ++i) assert(!remote.player[i].taps);
    online.inputs[LAST_PLAYER] = (LcInput){0};
    online.time = 1;
    step(&remote, &online);
    assert(remote.hits == 1); /* Idle/reserved humans never run the bot. */
    Counter counter = {0};
    LcRound r = {.count = 2, .seed = 103, .winner = -1, .dt = 1.f / 60};
    initialize(&counter, &r, &(LcPregameContext){0});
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
    r.sound[0] = 0;
    counter.hits = counter.target - 1;
    p->charges = 1;
    p->taps = 0;
    r.time += .2f;
    r.tick++;
    step(&counter, &r);
    assert(counter.locked && r.winner == -1 && r.badges == 1 && r.rank == 100);
    assert(!strcmp(r.sound, "press,door"));
    unsigned variants = 0;
    for (int j = 0; j < 12; j++) {
        assert(counter.screams[j] < 12);
        variants |= 1u << counter.screams[j];
    }
    assert(variants == 4095);
    LcRound effects = r;
    const float offsets[] = {.126f, .8f, 5.0f};
    const char *sounds[] = {"cry", "flame", "cheer"};
    for (int j = 0; j < 3; j++) {
        effects.time = counter.endTime + offsets[j];
        effects.sound[0] = 0;
        step(&counter, &effects);
        assert(!strncmp(effects.sound, sounds[j], strlen(sounds[j])));
        effects.time += effects.dt;
        effects.sound[0] = 0;
        step(&counter, &effects);
        assert(!*effects.sound);
    }
    LcScene scene = {0};
    draw(&counter, &r, &scene);
    assert(scene.props == 2 && scene.orthoHeight > 0 && scene.clickRadius > 0);
    assert(scene.prop[0].at.y + .93f < scene.prop[1].at.y + .12f);
    assert(!strcmp(scene.face[0], "focused") && !*scene.face[1]);
    // A press must still show its body recovery after the old 75 ms cutoff.
    for (int k = 0; k < 2; k++) {
        LcRound pose = r;
        pose.time = p->press + (k ? .3f : .12f);
        LcScene motion = {0};
        draw(&counter, &pose, &motion);
        assert(!strcmp(motion.actor[0].clip, "button_press"));
        assert(fabsf(motion.actor[0].time - (pose.time - p->press)) < .00001f);
    }
    LcRound recovered = r;
    recovered.time = p->press + .41f;
    LcScene neutral = {0};
    draw(&counter, &recovered, &neutral);
    assert(!strcmp(neutral.actor[0].clip, "idle"));
    LcScene replay = scene;
    lc_face(&scene, 0, NULL);
    assert(!*scene.face[0] && !strcmp(replay.face[0], "focused"));
    assert(!rules(&(LcHost){.api = LC_API, .size = sizeof(LcHost), .sceneSize = sizeof(LcScene) - 1}));
    assert(rules(&(LcHost){.api = LC_API,
                           .size = sizeof(LcHost),
                           .sceneSize = sizeof(LcScene),
                           .roundSize = sizeof(LcRound),
                           .runtime = &lc_runtime_v1}));
    r.time += 6;
    step(&counter, &r);
    assert(counter.hits == counter.target && r.winner == -1);
    scene = (LcScene){0};
    draw(&counter, &r, &scene);
    assert(scene.actor[0].scale && !scene.actor[1].scale && scene.props == 3);
    r.time += 5;
    step(&counter, &r);
    assert(r.winner == 0);
    Counter timer = {.hits = 1, .last = 1};
    LcRound late = {.winner = -1, .tick = 3600, .time = 60, .count = 2, .pressed = ACTION};
    step(&timer, &late);
    assert(timer.locked && timer.hits == 1);
    late.time += 10;
    step(&timer, &late);
    assert(late.winner == 1);
    lc_win(&r, 1);
    assert(r.winner == 0);
    return 0;
}
