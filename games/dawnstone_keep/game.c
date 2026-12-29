#include <licornus/game.h>
enum Signal { GREEN, AMBER, RED };
typedef struct {
    float distance, delay, speed, stun;
    bool moving;
    int faults;
} Runner;
typedef struct {
    Runner runner[LC_PLAYERS];
    float until;
    enum Signal signal;
} Race;
static void step(void *data, LcRound *r) {
    Race *c = data;
    if (!r->tick) {
        c->until = 2.35f;
        for (unsigned i = 0; i < r->count; i++) {
            c->runner[i].speed = i ? 4.1f + lc_rand(r, 840) * .001f : 5;
            c->runner[i].delay = .18f + lc_rand(r, 310) * .001f;
        }
    }
    if (r->time >= c->until) {
        c->signal = (c->signal + 1) % 3;
        c->until = r->time + (c->signal == RED     ? 1.1f + lc_rand(r, 1100) * .001f
                              : c->signal == AMBER ? .63f
                                                   : 1.6f + lc_rand(r, 1600) * .001f);
        for (unsigned i = 0; i < r->count; i++) {
            c->runner[i].delay = r->time + .08f + lc_rand(r, 620) * .001f;
        }
        lc_sound(r, "tap");
    }
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = &c->runner[i];
        bool run = i ? (r->time < p->delay ? p->moving : c->signal == GREEN) : (r->held & ACTION) != 0;
        if (r->time < p->stun) {
            run = false;
        }
        if (run && c->signal == RED) {
            p->distance = floorf(p->distance / 10) * 10;
            p->stun = r->time + .85f;
            p->faults++;
            run = false;
            lc_highlight(r, i, "Caught by the sentinel", 32);
        }
        p->moving = run;
        if (run) {
            p->distance += p->speed * r->dt;
        }
        if (p->distance >= 40) {
            lc_win(r, i);
            if (!p->faults) {
                lc_badge(r, i);
            }
            float gap = 40;
            for (unsigned j = 0; j < r->count; j++) {
                if (j != i) {
                    gap = fminf(gap, 40 - c->runner[j].distance);
                }
            }
            lc_highlight(r, i, gap < 1 ? "Photo finish" : "Through the gate", gap < 1 ? 97 : 71);
            return;
        }
    }
    if (r->time > 60) {
        lc_win(r, -2);
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Race *c = data;
    float width = fmaxf(4, r->count * .77f + 1);
    unsigned light = ((unsigned[]){0x28ee65, 0xffc228, 0xff2424})[c->signal];
    float z = -c->runner[0].distance;
    lc_camera(s, 0, 4.9f, z + 6.5f, 0, -.32f, .91f);
    lc_box(s, 0, -.75f, -20, 160, 1, 140, 0x426b61);
    for (int k = -5; k <= 5; k++) {
        float h = 10 + 4 * cosf(k * 7.1f);
        lc_box(s, k * 8, h / 2, -68, 7.9f, h, 9, 0x777494);
    }
    lc_box(s, 0, -.18f, -20, 2 * width, .32f, 53, 0x82797e);
    for (int k = 0; k <= 4; k++) {
        lc_box(s, 0, .01f, -10 * k, 2 * width, .025f, .22f, k == 4 ? 0xffdb69 : 0xfaf2da);
    }
    for (int j = -1; j <= 1; j += 2) {
        lc_box(s, j * width, 1, -20, .75f, 2, 54, 0x726c96);
        for (int k = 0; k < 18; k++) {
            float x = j * width, z1 = 6 - 3 * k;
            lc_box(s, x, 2.3f, z1, 1, .72f, 1.3f, 0x796b8d);
            if (k % 4 == 0) {
                lc_box(s, x, 2.7f, z1, 1.55f, 5.4f, 1.55f, 0x52466b);
                lc_box(s, x, 4.3f, z1 + 1, .9f, 1.6f, .15f, light);
            }
        }
        lc_box(s, j * width * .8f, 3, -42, 2, 6, 3, 0x554767);
    }
    lc_box(s, 0, 5, -42, width * 1.6f, 1.3f, 2, 0x544471);
    lc_box(s, 0, 4.9f, -40.93f, 3, .87f, .2f, light);
    for (unsigned i = 0; i < r->count; i++) {
        const Runner *p = c->runner + i;
        float lane = i == 0 ? 0 : (int)((i + 1) / 2) * (i % 2 ? 1 : -1) * 1.35f;
        lc_actor(s, i, lane, 0, -p->distance, LC_PI, p->moving ? "run" : "idle", r->time + i * .13f);
        if (r->time < p->stun) {
            lc_face(s, i, "hurt");
        }
        lc_box(s, lane, .018f, -p->distance, .65f, .02f, .65f, r->color[i]);
    }
    lc_heading(s, "%s   /   %.1f m", ((const char *[]){"RUN", "BRAKE", "STOP"})[c->signal],
               c->runner[0].distance);
    lc_detail(s, "Gate at 40 m     /     %d penalties", c->runner[0].faults);
    lc_meter(s, c->runner[0].distance / 40);
}
LC_GAME(.id = "dawnstone_keep", .state_size = sizeof(Race), .step = step, .draw = draw,
        .badge = "Perfect Timing", .description = "Win the race without moving on red.")
