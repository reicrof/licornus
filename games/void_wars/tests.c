#include "game.c"
#include <assert.h>
static LcRound blank(Sector *g) {
    LcRound r = {.seed = 37, .dt = 1.f / 60, .count = 2, .winner = -1};
    initialize(g, &r, NULL);
    g->rocks = 0;
    g->t = 1;
    g->pilot[0].p = (LcXZ){0, 0};
    g->pilot[1].p = (LcXZ){8, 0};
    g->pilot[0].aim = (LcXZ){1, 0};
    return r;
}
static void equipment_tests(void) {
    Sector g;
    LcRound r = blank(&g);
    Pilot *p = g.pilot, *q = p + 1;
    for (int k = 0; k < 5; k++) {
        g.drop[g.drops++] = (Drop){{0}, k, 200};
    }
    pickups(&g, &r);
    assert(p->shield == 3 && p->weapon == 7 && p->rapidEnd == 721);
    fire(&g, &r, 0);
    assert(p->fireAt == 21 && g.bolts == 3 && g.bolt[0].bounces == 2 && g.bolt[0].explosive);
    g.t = 600;
    g.drop[g.drops++] = (Drop){{0}, 1, 800};
    pickups(&g, &r);
    g.t = 721;
    pickups(&g, &r);
    assert(p->weapon == 7 && p->weaponEnd == 1320 && p->shield == 0);
    g.base[0].cash = 65;
    assert(purchase(&g, &r, 0) && g.base[0].hp == 40);
    p->p = docks[1];
    assert(purchase(&g, &r, 0) && p->lasers == 3 && !purchase(&g, &r, 0));
    g.base[1].at = (LcXZ){40, 0};
    q->shield = 3;
    abilities(&g, &r, 0, (Order){.act = BEAM, .aim = {1, 0}});
    lasers(&g, &r, 0);
    lasers(&g, &r, 0);
    assert(q->hp == 1 && g.base[1].hp == 25 && p->damage == 10 && p->lasers == 2);
    abilities(&g, &r, 0, (Order){.act = HOME});
    assert(!p->beamEnd && p->weapon == 7 && p->lasers == 2);
    g.base[0].cash = 15;
    hurt(&g, &r, 0, 1, 5);
    assert(p->hp == 3);
    g.t += 30;
    hurt(&g, &r, 0, 1, 5);
    hurt(&g, &r, 0, 1, 5);
    assert(!p->hp && g.base[0].cash == 5 && !p->weapon && !p->lasers);
    g.t += 180;
    survival(&g, &r, 0);
    assert(p->hp == 3 && p->immune == g.t + 60);
    siege(&g, &r, 1, 0, 25);
    assert(q->comeback && q->weapon == 4 && g.coins >= 10);
    g.base[1].cash = 40;
    q->p = docks[0];
    assert(purchase(&g, &r, 1) && g.base[1].hp == 10);
    g.t += 299;
    survival(&g, &r, 1);
    assert(g.base[1].hp == 10);
    g.t++;
    survival(&g, &r, 1);
    assert(g.base[1].hp == 11);
    siege(&g, &r, 1, 0, 1);
    retaliate(&g, &r, 1);
    assert(g.bolts == 4 && g.bolt[3].turret);
}
static void weapons_tests(void) {
    Sector g;
    LcRound r = blank(&g);
    Pilot *p = g.pilot, *q = p + 1;
    p->charges = 1;
    abilities(&g, &r, 0, (Order){.act = BOMB, .cursor = {100, 0}});
    assert(p->charges);
    abilities(&g, &r, 0, (Order){.act = BOMB, .cursor = {4, 0}});
    fire(&g, &r, 0);
    fields(&g, &r);
    assert(p->v.x > 0 && q->v.x < 0 && g.bolt[0].bent == 1);
    hurt(&g, &r, 0, 1, 3);
    g.t += 180;
    fields(&g, &r);
    assert(q->hp == 1 && !p->bombEnd && q->v.x == 20);
    r = blank(&g);
    abilities(&g, &r, 1, (Order){.act = PULSE});
    Bolt b = {.p = {0, 0}, .v = {60, 0}, .expires = 100};
    for (; g.t <= 7; g.t++) {
        assert(flight(&g, &r, &b));
    }
    assert(b.owner == 1 && b.v.x < 0);
    // Pilot shots move immediately. Base shots first move on the next tick.
    g.t = 55;
    g.radius = 200;
    p->p = (LcXZ){0};
    q->p = (LcXZ){0, -6};
    fire(&g, &r, 0);
    Bolt shot = g.bolt[g.bolts - 1];
    for (; g.t < 105; g.t++) {
        assert(flight(&g, &r, &shot));
    }
    assert(!flight(&g, &r, &shot) && fabsf(shot.p.x - 50.8f) < .001f);
    g.radius = 42;
    g.t = 55;
    b = (Bolt){.p = {41.5f, 0}, .v = {60, 0}, .bounces = 2, .expires = 100};
    assert(flight(&g, &r, &b) && b.bounces == 1 && b.v.x < 0);
    g.rock[g.rocks++] = (Rock){.p = {5, 0}, .size = 3, .slot = 1, .id = ++g.serial};
    p->beamEnd = 90;
    p->beam = p->aim;
    lasers(&g, &r, 0);
    lasers(&g, &r, 0);
    assert(g.rocks == 2 && g.coins >= 6 && g.coins <= 8);
    g.rock[0].hot = true;
    strike(&g, &r, 0, 0, 1);
    assert(g.rock[0].fuse == 97);
    g.t = 97;
    chaos(&g, &r);
    assert(g.rocks == 2);
    g.t = 1500;
    chaos(&g, &r);
    assert(g.warnings == 1);
    g.t = 1680;
    chaos(&g, &r);
    assert(!g.warnings && g.rocks == 3);
    g.t = SURGE;
    chaos(&g, &r);
    assert(g.surge && g.warnings);
}
static void ranking(void) {
    Sector g;
    LcRound r = blank(&g);
    g.pilot[1].bases++;
    g.pilot[0].damage = 300;
    g.t = END;
    resolve(&g, &r);
    assert(r.winner == 1);
    r = blank(&g);
    g.pilot[1].damage++;
    g.pilot[0].eliminated = g.pilot[1].eliminated = 1;
    resolve(&g, &r);
    assert(r.winner == 1);
    r = blank(&g);
    g.pilot[0].eliminated = 1;
    resolve(&g, &r);
    assert(r.winner == 1);
}
static void turning_beam(void) {
    Sector g;
    LcRound r = blank(&g);
    Pilot *p = g.pilot;
    p->lasers = 1;
    pilot_tick(&g, &r, 0, (Order){.act = BEAM, .aim = {1, 0}});
    g.t++;
    pilot_tick(&g, &r, 0, (Order){.aim = {0, 1}});
    assert(p->beamEnd > g.t && p->beam.z == 1 && p->beam.x == 0);
    assert(in_beam(p, local(p, 0, 9), .55f) && !in_beam(p, local(p, 9, 0), .55f));
    LcScene scene = {0};
    draw(&g, &r, &scene);
    assert(scene.bloomStrength > 0 && scene.boxes > 1);
}
int main(void) {
    turning_beam();
    LcPlot plot = {0};
    assert(!lc_stroke(&plot, NAN, 0, 10, 20, 1, ICE, 255, 0));
    assert(!lc_stroke(&plot, -10, 0, -30, 20, 1, ICE, 255, 0));
    for (int k = 0; k < LC_STROKES; k++) {
        assert(lc_stroke(&plot, -40, 0, 10, 100, 1, ICE, 255, 0));
    }
    assert(!lc_stroke(&plot, 0, 0, 100, 100, 1, ICE, 255, 0));
    equipment_tests();
    weapons_tests();
    ranking();
    for (int n = 2; n <= 12; n += 5) {
        Sector g;
        LcRound r = {.count = n, .seed = 983, .winner = -1, .dt = 1.f / 60};
        initialize(&g, &r, NULL);
        unsigned peak = 0;
        for (; r.winner == -1 && r.tick < END; r.tick++) {
            r.sound[0] = 0;
            step(&g, &r);
            assert(g.rocks <= ROCKS && g.coins <= COINS && g.drops <= DROPS && g.bolts <= BOLTS);
            for (int i = 0; i < n; i++) {
                Pilot p = g.pilot[i];
                assert(isfinite(p.p.x + p.p.z) && p.hp >= 0 && p.hp <= 3 && g.base[i].cash >= 0);
            }
            if (r.tick % 41 == 0) {
                LcScene s = {0};
                draw(&g, &r, &s);
                if (s.plot.count > peak) {
                    peak = s.plot.count;
                }
            }
        }
        assert(r.winner >= 0 && r.rank > 0);
        printf("VoidWars %d pilots, %d ticks, max %u strokes, winner %d (%d bases)\n", n, r.tick, peak,
               r.winner, g.pilot[r.winner].bases);
    }
    return 0;
}
