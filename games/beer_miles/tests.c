#include "game.c"
#include <assert.h>

static void close_to(float got, float want) { assert(fabsf(got - want) < .0001f); }
int main(void) {
    LcBindings keys = {0};
    bindings(NULL, &keys);
    assert(keys.actions[0].keys[0] == 'E' && keys.actions[0].bit == ACTION && (keys.startHeld & ACTION));
    Mile mile = {.winner = -1};
    LcRound input = {.dt = 1.f / 60, .held = ACTION, .count = 1};
    Lane *lane = mile.lane;
    for (int n = 0; n < 240; ++n) {
        step(&mile, &input);
    }
    assert(lane->drinking && lane->lift > .37f);
    close_to(lane->runner.drunk, .5f);
    input.held = BOOST;
    for (int n = 0; n < 90; ++n) {
        step(&mile, &input);
    }
    assert(lane->runner.speed > 20);
    input.held |= ACTION;
    step(&mile, &input);
    assert(!lane->drinking && lane->action == DRINK);
    for (int n = 0; n < 90; ++n) {
        step(&mile, &input);
    }
    assert(lane->drinking && lane->runner.drunk > .6f && !lane->runner.speed);
    LcScene scene = {0};
    Lane walking = {.runner = {.speed = 6}};
    runner(&walking, &input, 0, 1, 0, &scene);
    assert(!strcmp(scene.actor[0].clip, "carry_walk"));
    walking.runner.speed = 13;
    runner(&walking, &input, 0, 1, 0, &scene);
    assert(scene.blend[0].weight > 0 && scene.blend[0].weight < 1);
    Runner p = {0};
    advance(&p, DRINK, 8);
    assert(p.drunk == 1 && p.stomach == 1 && !p.speed && !p.progress);
    advance(&p, RUN, 2);
    close_to(p.speed, 50);
    close_to(p.progress, 50.f / 45);
    close_to(p.nausea, .7f);
    advance(&p, DRINK, .5f);
    close_to(p.speed, 25);
    p = (Runner){.speed = 25};
    advance(&p, DRINK, 1);
    close_to(p.drunk, .0625f);
    close_to(p.progress, 6.25f / 45);
    p = (Runner){.speed = 45, .nausea = .95f, .drunk = .9f, .stomach = .6f};
    nausea(&p, sympathy(1.1f, 2));
    assert(p.penalty == STOP_SICK);
    advance(&p, REST, .4f);
    close_to(p.stomach, .6f);
    close_to(p.speed, 25);
    advance(&p, REST, .5f);
    assert(p.vomits == 1 && p.remaining == 4.5f && !p.stomach);
    close_to(p.drunk, .6f);
    close_to(p.deficit, 10);
    advance(&p, RUN, 4.5f);
    close_to(p.deficit, 10);
    advance(&p, WALK, 2);
    close_to(p.deficit, 9);
    close_to(p.speed, 6);
    p = (Runner){.drunk = 1, .nausea = .7f};
    advance(&p, RUN, 17);
    assert(!p.penalty);
    advance(&p, RUN, .01f);
    assert(p.penalty == STOP_BURP);
    advance(&p, REST, 1);
    assert(p.penalty == BURPING && p.drunk == 1);
    p = (Runner){.drunk = 1};
    advance(&p, RUN, 36.99f);
    assert(!finished(&p));
    advance(&p, RUN, .02f);
    assert(finished(&p));
    close_to(sympathy(0, -1.99f), .1f);
    close_to(sympathy(1, 5.2f), .3f);
    close_to(sympathy(2.1f, 0), 0);
    for (unsigned seed = 1; seed <= 28; seed++) {
        LcRound r = {.count = 12, .dt = 1.f / 60, .seed = seed, .winner = -1};
        Mile m = {0};
        initialize(&m, &r, NULL);
        for (; r.tick < 5600 && r.winner == -1; r.tick++) {
            r.time = r.tick * r.dt;
            r.held = r.tick < 490 ? ACTION : BOOST;
            r.sound[0] = 0;
            step(&m, &r);
            if (r.tick == 230) {
                LcScene s = {0};
                draw(&m, &r, &s);
                assert(s.mounted == 4095 && s.props == 42);
            }
        }
        assert(r.winner >= 0 && r.badges && m.lane->runner.vomits > 0 && m.lane->prints > 0);
        assert(finished(&m.lane[m.winner].runner));
    }
    puts("Beer Miles controls, acceleration, digestion, penalties, spills and 28 full races passed");
}
