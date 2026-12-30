#include <assert.h>
#define LC_ENTRY hot_rules
#include "game.c"
static Match g;
static LcRound r;
static LcScene scene;
static void reset(int n) {
    r = (LcRound){.count = n, .seed = 22, .winner = -1, .dt = 1.f / 60};
    initialize(&g, &r, NULL);
}
static void update(unsigned pressed) {
    r.tick++;
    r.held = pressed;
    r.pressed = pressed;
    r.sources = r.loops = 0;
    r.sound[0] = 0;
    step(&g, &r);
}
static void timing(void) {
    assert(fabs(height(.275) - 1.2) < 1e-6 && height(air) == 0 && height(-.1) == 0);
    assert(fabs(cycles(ramp) - (ramp / start + ramp / fastest) * .5) < 1e-6);
    assert(fabs(cycles(300.72) - cycles(300) - 1) < 1e-6);
    for (int i = 0; i < 500; i++) {
        Contact c = interval(i);
        assert(fabs(cycles(time_at(i + .5)) - i - .5) < 1e-8);
        assert(fabs(rope_at(c.from).z - .35) < 1.e-5);
        assert(fabs(rope_at(c.to).z + .35) < 1.e-5);
        assert(clears(c, (c.from + c.to - air) * .5));
        assert(!clears(c, c.from) && !clears(c, c.to - air));
        assert(!clears(c, c.from - .01) && !clears(c, c.to - .54));
    }
    reset(2);
    assert(jump(&g, 0, 0));
    assert(!jump(&g, 0, .549) && jump(&g, 0, .55));
    // A legal second take-off before the decision must not erase a clear.
    g.pass = 68;
    g.contact = interval(68);
    double at = g.contact.from - .42;
    assert(jump(&g, 0, at) && jump(&g, 0, at + air));
    assert((g.p[0].safe & 1) && at + air < g.contact.to + settle);
    resolve(&g, &r);
    assert(r.winner == 0 && g.p[0].cleared == 1);
    reset(4);
    double end = g.contact.to + settle;
    while ((g.tick + 1) / 60. < end) {
        update(0);
    }
    assert(g.alive == 15 && g.pass == 0);
    update(0);
    assert(g.alive == 14 && g.pass == 1 && g.p->eliminated < end);
    r.practice = true;
    update(RECALL);
    assert(g.alive == 15 && g.tick == 1);
    update(ACTION);
    double last = g.p->last;
    for (int k = 0; k < 40; k++) {
        r.held = ACTION;
        r.pressed = 0;
        step(&g, &r);
    }
    assert(g.p->last == last);
}
static void tied(void) {
    reset(6);
    g.p[1].safe = g.p[3].safe = g.p[4].safe = 1;
    resolve(&g, &r);
    assert(r.winner == -1 && g.alive == 26 && g.pass == 1);
    g.p[1].safe = g.p[4].safe = 1;
    resolve(&g, &r);
    resolve(&g, &r);
    assert(lc_winners(&r) == 18 && r.place[1] == 1 && r.place[4] == 1 && r.place[3] == 3);
    assert(r.place[5] == 4 && r.place[2] == 4 && r.place[0] == 4);
    assert(g.p[1].cleared == 2 && g.p[3].cleared == 1);
    reset(10);
    resolve(&g, &r);
    assert(lc_winners(&r) == 1023);
}
static void scenes(void) {
    for (int n = 2; n <= 10; n++) {
        reset(n);
        for (int i = 0; i < 144; i++) {
            g.tick = i;
            scene = (LcScene){0};
            draw(&g, &r, &scene);
            assert(scene.lights == 4 && scene.boxes == 96 && scene.radiance[95] > 0);
            assert(scene.light[1].shadow && !scene.light[0].shadow);
            assert(scene.burstCount >= 3 && scene.burstCount < 12);
            LcVec center = rope_at(i / 60.);
            for (int k = 0; k <= 96; k++) {
                float x, y;
                LcVec a = rope_point(span(n), center, k);
                assert(lc_project(&scene, a, &x, &y));
                if (!k || k == 96) {
                    assert(fabs(a.y - pivot) < .00001f && fabsf(a.z) < .00001f);
                }
                if (fabsf(a.x) <= span(n)) {
                    assert(a.y == center.y && a.z == center.z);
                }
            }
        }
    }
    assert(lc_mix(0, 0xffffff, .5f) == 0x808080);
    assert(!lc_point_light(&scene, (LcPointLight){.intensity = 1, .radius = NAN}));
    assert(!lc_emit(&scene, (LcVec){0}, 0, 56, (LcParticles){.radius = 1, .life = 1, .count = 300}));
    assert(!lc_emission(&scene, NAN));
}
static void endurance(void) {
    reset(10);
    LcSettings settings = {0};
    LcPregameContext ctx = {0};
    LcTutorialAction action = {.id = 1, .value = 1};
    assert(choose(&ctx, &action, &settings) == LC_RESTART_PRACTICE);
    action.player = 99;
    assert(choose(&ctx, &action, &settings) == LC_REJECT_CHANGE);
    initialize(&g, &r, &(LcPregameContext){.settings = settings});
    assert(!g.ladder);
    r.practice = true;
    initialize(&g, &r, &(LcPregameContext){.settings = settings});
    update(RECALL);
    assert(g.ladder);
    for (int k = 0; k < 7200; k++) {
        double ideal = (g.contact.from + g.contact.to - air) * .5;
        update((g.tick + 1) / 60. >= ideal && g.p->last < ideal - .01 ? ACTION : 0);
        assert(r.winner == -1 && g.p[9].out < 0 && g.p[0].out < 0);
    }
    assert(g.pass > 140 && !r.badges);
    while (r.winner == -1 && g.tick < 7450) {
        update(0);
    }
    assert(r.winner == 9);
}
static void rounds(void) {
    for (int count = 2; count <= 10; count++) {
        reset(count);
        while (r.winner == -1 && g.tick < 5400) {
            double ideal = (g.contact.from + g.contact.to - air) * .5;
            update((g.tick + 1) / 60. >= ideal && g.p->last < ideal - .01 ? ACTION : 0);
        }
        printf("%d jumpers  %d clears  %.2fs\n", count, g.p->cleared, g.tick / 60.);
        assert(r.winner == 0 && g.p->cleared == 9 + 3 * (count - 1) && r.badges & 1);
    }
    reset(3);
    while (r.winner == -1 && g.tick < 3600) {
        update(0);
    }
    assert(r.winner == 2 && g.p->out == 0 && g.p[1].out == 11);
}
int main(void) {
    timing();
    tied();
    scenes();
    endurance();
    rounds();
    return 0;
}
