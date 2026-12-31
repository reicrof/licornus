#include <assert.h>
#define LC_ENTRY rules
#include "game.c"

static Match g;
static LcRound r;
static LcScene scene;
static void setup(int n) {
    r = (LcRound){.count = n, .winner = -1, .dt = dt, .seed = 773};
    initialize(&g, &r, NULL);
}
static void tick(void) {
    r.tick++;
    r.time += dt;
    r.sources = r.loops = 0;
    step(&g, &r);
    r.pressed = 0;
}
static float all_blocks(V start, V end, float min) {
    V d = lc_sub(end, start);
    float best = lc_disk_exit(start, d, 130);
    for (int j = 0; j < SOLID + WALLS; j++) {
        const Block *b = cover + j;
        if (!solid(&g, j) || b->height < min) {
            continue;
        }
        V u = axes(lc_sub(start, b->center), b->axis), v = axes(d, b->axis);
        LcVec normal;
        float t = lc_cast_box(lc_xyz(u, 0), lc_xyz(v, 0), lc_xyz(b->half, 1), &normal);
        if (fabsf(u.x) < b->half.x && fabsf(u.z) < b->half.z) {
            t = 0;
        }
        best = fminf(best, t);
    }
    return best;
}
static void map_test(void) {
    setup(8);
    assert(SOLID == 522 && WALLS == 6);
    for (int i = 0; i < 12; i++) {
        V p = spawns[i];
        assert(!resolve(&g, &p, 2.45f));
    }
    for (int i = 0; i < 640; i++) {
        V p = offset((V){0}, i * .73f, lc_rand(&r, 129)), e = offset(p, i * 1.394f, lc_rand(&r, 90) + 1);
        float h = (i & 1) ? 3 : 0;
        assert(fabsf(trace(&g, p, e, h, NULL) - all_blocks(p, e, h)) < .0001f);
    }
    V v = {0, 0};
    assert(lc_push_disk(&v, 2, (V){2, 1}));
    assert(fabsf(v.z) == 3);
    const Block *b = cover + SOLID;
    V a = lc_sub(b->center, lc_mul(b->axis, 3.5f)), end = lc_add(b->center, lc_mul(b->axis, 3.5f));
    int wall;
    assert(trace(&g, a, end, 0, &wall) < 1 && wall == 0);
    g.wall[0] = 0;
    assert(trace(&g, a, end, 0, NULL) == 1);
    for (int i = 0; i < 8; i++) {
        g.p[i].hp = 0;
    }
    g.p[1].hp = 50;
    g.p[1].pos = spawns[0];
    assert(farthest(&g, &r, 0) == 6);
}
static void selection(void) {
    setup(3);
    draw(&g, &r, &scene);
    assert(scene.freeCursor);
    r.pointer = (LcPointer){.x = (card(2) + 50) / 1280, .y = .37f, .inside = true};
    r.pressed = ACTION;
    tick();
    Tank *p = g.p;
    assert(g.playing && p->kind == RHINO && p->hp == 80);
    r.held = BOOST | RIGHT;
    r.pointer.dx = -180;
    tick();
    assert(p->speed > 0 && p->speed < .2f && p->gun != p->heading);
    r.pointer.dx = 0;
    r.held = 0;
    g.tick = 90;
    damage(&g, &r, 1, 0, 80, true);
    assert(!p->hp && p->deaths == 1 && g.p[1].score == 1);
    r.pressed = FIRST;
    tick();
    for (int i = 1; i < 180; i++) {
        tick();
    }
    assert(p->kind == JEEP && p->hp == 30 && p->protect == g.tick + 90);
    assert(r.points[1] == 1 && g.p[1].streak == 1 && r.pointMask == 7);
    damage(&g, &r, 1, 0, 30, true);
    assert(p->hp == 30);
    g.tick += 18;
    assert(shoot(&g, &r, 0, false) && !p->protect && p->ready == g.tick + 8);
    assert(!shoot(&g, &r, 0, false));
    for (int j = 0; j < 3; j++) {
        deploy(&g, 1, 4);
        g.p[1].protect = 0;
        damage(&g, &r, 0, 1, 100, true);
    }
    assert(p->deaths && (r.badges & 1) && r.points[0] == 3);
    setup(2);
    for (int i = 0; i < 479; i++) {
        tick();
    }
    assert(!g.playing);
    tick();
    assert(g.playing && p->kind == STRIKER && g.tick == 0);
}
static void powers_test(void) {
    setup(2);
    g.playing = true;
    g.tick = 120;
    Tank *p = g.p;
    p->pos = pads[0];
    p->hp = 7;
    p->held = SHIELD;
    p->charges = 1;
    g.pad[0].kind = TURBO;
    supplies(&g, &r);
    assert(g.pad[0].kind == TURBO);
    g.pad[0].kind = REPAIR;
    supplies(&g, &r);
    assert(!g.pad[0].kind && g.pad[0].refill == 840 && p->hp == 50 && p->held == SHIELD);
    power(&g, &r, 0);
    assert(p->shield == 30 && p->shieldEnd == 720);
    damage(&g, &r, 1, 0, 35, true);
    assert(!p->shield && p->hp == 45);
    p->held = TURBO;
    p->charges = 1;
    power(&g, &r, 0);
    assert(p->turbo == 420);
    p->held = MINE;
    p->charges = 3;
    power(&g, &r, 0);
    assert(g.mines == 1 && p->charges == 2);
    p->pos = g.mine[0].pos;
    g.tick += 48;
    supplies(&g, &r);
    assert(g.mines == 1 && !g.mine->clear);
    p->pos = spawns[0];
    supplies(&g, &r);
    assert(g.mine->clear);
    p->pos = g.mine[0].pos;
    p->hp = 30;
    supplies(&g, &r);
    assert(!p->hp && p->score == -1 && r.points[0] == -1 && !g.mines && !p->turbo && !p->held);
    g.tick = 840;
    supplies(&g, &r);
    assert(g.pad[0].kind);
    deploy(&g, 0, 0);
    g.p[1].pos = offset(p->pos, p->gun, 15);
    p->held = MISSILE;
    p->charges = 3;
    power(&g, &r, 0);
    assert(g.shots == 1 && p->charges == 2 && g.shot->target == 1 && !p->protect);
    assert(lock_on(&g, 0, p->pos, p->gun + 1) == -1);
}
static void shells(void) {
    setup(2);
    g.tick = 120;
    const Block *b = cover + SOLID;
    for (int i = 0; i < 4; i++) {
        V start = lc_sub(b->center, b->axis);
        g.shot[g.shots++] = (Shot){start, lc_mul(b->axis, .9f), 0, i ? STRIKER : JEEP, -1, 300, false};
        projectiles(&g, &r);
        assert(!g.shots && g.wall[0] == (i == 0 ? 50 : i == 1 ? 30 : i == 2 ? 10 : 0));
    }
    g.p[0].kind = RHINO;
    g.p[1].pos = offset(g.p[0].pos, g.p[0].gun, 5);
    g.p[1].kind = STRIKER;
    g.p[1].hp = 50;
    assert(shoot(&g, &r, 0, false));
    projectiles(&g, &r);
    assert(g.p[1].hp == 20 && g.p[0].hp == 35);
}
static void rounds(void) {
    static Match copy;
    for (int count = 2; count <= 8; count += 2) {
        setup(count);
        r.pressed = SECOND;
        tick();
        int kills = 0;
        for (int j = 0; j < DURATION && r.winner == -1; j++) {
            tick();
            if (j == 2400) {
                copy = g;
                LcRound earlier = r;
                for (int i = 0; i < 60; i++) {
                    tick();
                    earlier.sources = earlier.loops = 0;
                    earlier.tick++;
                    earlier.time += dt;
                    step(&copy, &earlier);
                }
                assert(!memcmp(&copy, &g, sizeof g));
                j += 60;
            }
            if (!(j % 240)) {
                memset(&scene, 0, sizeof scene);
                draw(&g, &r, &scene);
                assert(scene.groundProp && scene.marks.sequence == g.tracks.sequence);
                if (j >= 2400) {
                    assert(scene.marks.sequence > 0);
                }
                assert(scene.props < 128 && scene.copies < 256 && scene.boxes < LC_BOXES);
            }
        }
        for (int i = 0; i < count; i++) {
            kills += g.p[i].kills;
        }
        printf("Tank Rumble %d seats %d ticks %d kills\n", count, g.tick, kills);
        assert(kills >= 2);
        assert(r.winner >= 0 && r.place[r.winner] == 1);
    }
}
int main(void) {
    int objects = 0;
    for (unsigned i = 0; i < sizeof grove / sizeof *grove; i++) {
        assert(grove[i].count > 0);
        objects += grove[i].count;
    }
    assert(objects > 1300 && objects <= 4096);
    setup(8);
    assert(!lc_loop_at(&r, LC_PLAYERS, "car", (LcVec){0}, 1, 10, 1, 1));
    assert(!lc_loop_at(&r, 0, "car", (LcVec){0}, 1, 10, 1, NAN));
    for (int i = 1; i < 8; i++) {
        g.p[i].pos = offset(g.p->pos, 0, 50 - i * 5);
    }
    engines(&g, &r);
    assert(r.loops == (1 | 32 | 64 | 128));
    assert(fabsf(r.loop[0].pitch - .82f) < .001f);
    g.p->rate = spec[1].forward;
    engines(&g, &r);
    assert(fabsf(r.loop[0].pitch - 1.27f) < .001f);
    map_test();
    selection();
    powers_test();
    shells();
    rounds();
    return 0;
}
