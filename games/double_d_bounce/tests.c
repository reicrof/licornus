#include "game.c"
#include <assert.h>
static float peak(float w, float d, bool high) {
    Spring p = {.width = w, .depth = d};
    float speed = launch(&p, high), y = 0, result = 0;
    for (int i = 0; i < 60; ++i) {
        speed -= .4f;
        y += speed / 60;
        result = fmaxf(result, y);
    }
    return result;
}
int main(void) {
    for (int id = -80; id < 1024; id += 2) {
        Spring a = generate(14, id), b = generate(14, id + 1);
        assert(a.width == b.width && a.shade == b.shade && a.depth == b.depth && a.y == b.y);
        assert(fabsf(b.x - a.x - a.width - .65f) < .001f);
    }
    for (int high = 0; high < 2; high++) {
        assert(fabsf(peak(2.3f, .45f, high) - .75f * (high ? 3.967f : 2.083f)) < .005f);
        assert(fabsf(peak(3.6f, 1.7f, high) - .75f * (high ? 7.285f : 3.123f)) < .005f);
    }
    LcRound r = {.dt = 1.f / 60, .count = 2, .winner = -1, .seed = 3};
    Bounce b;
    initialize(&b, &r, NULL);
    for (unsigned n = 2; n <= 12; n++) {
        LcRound group = r;
        group.count = n;
        Bounce spawn;
        initialize(&spawn, &group, NULL);
        for (unsigned k = 0; k < n; k++) {
            assert(spawn.seat[k].y == spawn.seat[0].y &&
                   fabsf(spawn.seat[k].x) + .5f < spawn.spring[0].width * .5f);
            for (unsigned j = 0; j < k; j++) {
                assert(fabsf(spawn.seat[j].x - spawn.seat[k].x) > .8f);
            }
        }
    }
    Jumper *p = b.seat, *q = p + 1;
    p->bubble = true;
    step(&b, &r);
    assert(!p->bubble && p->vy == 10 && !p->alive);
    b.time = 8;
    LcXZ bonus;
    assert(extra(&b, &bonus) && bonus.x == -17);
    b.time = 14;
    assert(!extra(&b, &bonus));
    b.time = 16;
    assert(extra(&b, &bonus) && bonus.z == 10);
    p->x = q->x = 0;
    p->y = q->y = 3;
    p->vy = q->vy = 0;
    b.spring[0] = (Spring){.width = 3, .depth = 1, .heart = true, .hy = 3};
    step(&b, &r);
    assert(p->hearts == 1 && !q->hearts && !b.spring[0].heart);
    assert(p->x < q->x);
    initialize(&b, &r, NULL);
    for (int i = 0; i < 2; i++) {
        b.seat[i].y = -11;
    }
    step(&b, &r);
    assert(lc_winners(&r) == 3 && r.points[0] == 0);
    r.winner = -1;
    r.tick = 5399;
    initialize(&b, &r, NULL);
    p->alive = q->alive = 5399;
    p->deaths = 1;
    step(&b, &r);
    assert(r.winner == 1 && r.points[1] == 105 && lc_winners(&r) == 2);
    for (unsigned seed = 1; seed <= 12; ++seed) {
        r = (LcRound){.count = 12, .seed = seed, .dt = 1.f / 60, .winner = -1};
        initialize(&b, &r, NULL);
        for (; r.tick < 5400 && r.winner == -1; r.tick++) {
            r.time = r.tick * r.dt;
            r.sound[0] = 0;
            step(&b, &r);
            if (!(r.tick % 60)) {
                LcScene s = {0};
                draw(&b, &r, &s);
                assert(s.props < 128 && s.canvas.count < 256);
                for (int n = 0; n < SPRINGS; ++n) {
                    assert(lc_length(b.spring[n].flex) < .361f);
                }
            }
        }
        assert(r.winner >= 0 && r.rank > 0);
    }
    puts("Spring pairs, takeoff heights, waves, rescues, scores and crowded rounds passed");
}
