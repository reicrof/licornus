#include "game.c"
#include <assert.h>

static void lobby(void) {
    LcPregameContext c = {.session = 2,
                          .round = 7,
                          .authority = true,
                          .count = 7,
                          .players = {{.id = 73}},
                          .round_info = {.count = 7, .seed = 31}};
    LcSettings *s = &c.settings;
    settings(&c, s);
    assert(s->round.value[0] == 2 && !s->round.value[1]);
    LcTutorial t = {0};
    lc_guide_add(&t, LC_GUIDE_HEADING, "Controls");
    tutorial(&c, &t);
    assert(t.count == 5 && t.blocks[0].maximum == 7 && t.blocks[2].selected &&
           !strcmp(t.blocks[4].text, "Controls"));
    assert(strstr(t.blocks[1].text, "120 HP") && strstr(t.blocks[1].text, "90 HP"));
    LcTutorialAction a = {2, 7, 73, TEAM_COUNT, 6};
    assert(configure(&c, &a, s) == LC_RESTART_PRACTICE);
    a.value = 7.5f;
    assert(configure(&c, &a, s) == LC_REJECT_CHANGE);
    a.value = 4.5f;
    assert(configure(&c, &a, s) == LC_REJECT_CHANGE);
    a.id = FRIENDLY_FIRE;
    a.value = 1;
    a.round--;
    assert(configure(&c, &a, s) == LC_REJECT_CHANGE);
    a.round++;
    c.authority = false;
    assert(configure(&c, &a, s) == LC_REJECT_CHANGE);
    c.authority = true;
    assert(configure(&c, &a, s) == LC_RESTART_PRACTICE);
    assert(s->round.value[0] == 6 && s->round.value[1] == 1);
    c.count = 4;
    settings(&c, s);
    assert(s->round.value[0] == 4);
}
static void roster(void) {
    for (unsigned n = 2; n <= 12; ++n) {
        for (unsigned k = 2; k <= n; ++k) {
            Sector g;
            LcRound r = {.seed = 71, .count = n, .dt = 1.f / 60, .winner = -1};
            LcSettings s = {.round.value = {k, 0}};
            initialize(&g, &r, &(LcPregameContext){.settings = s});
            assert(g.sides == (int)k && !g.friendly && g.teamMode);
            unsigned mask = 0;
            for (unsigned j = 0; j < k; ++j) {
                Base b = g.base[j];
                assert(b.hp == b.maximum && b.hp == (int)(30 * (n / k + (j < n % k))));
                assert(lc_dist(b.at, g.base[(j + 1) % k].at) > 55.99f);
                assert(!(mask & g.teams.members[j]));
                mask |= g.teams.members[j];
                assert(side(&g, b.owner) == (int)j && !b.cash);
            }
            assert(mask == (1u << n) - 1);
            for (unsigned i = 0; i < n; i++) {
                assert(!lc_dist(g.pilot[i].p, g.base[side(&g, i)].at));
            }
        }
    }
}
static LcRound arrange(Sector *g, int *mate) {
    LcRound r = {.count = 4, .seed = 73, .dt = 1.f / 60, .winner = -1};
    initialize(g, &r, NULL);
    g->rocks = 0;
    g->t = 10;
    *mate = -1;
    for (int i = 1; i < 4; ++i) {
        if (!enemies(g, 0, i)) {
            *mate = i;
        }
    }
    assert(*mate > 0);
    return r;
}
static void economy(void) {
    Sector g;
    int j;
    LcRound r = arrange(&g, &j);
    int team = side(&g, 0), enemy = g.base[1 - team].owner;
    Base *b = &g.base[team];
    g.pilot[j].p = docks[1];
    g.coin[g.coins++] = (Coin){.p = docks[1], .exclude = -1, .expires = 100};
    collect(&g, &r);
    assert(b->cash == 1 && !g.coins);
    b->cash = 35;
    assert(purchase(&g, &r, j) && g.pilot[j].lasers == 3 && !g.pilot[0].lasers && b->cash == 10);
    hurt(&g, &r, 0, enemy, 3);
    assert(!b->cash && g.pilot->rebirth == 190);
    siege(&g, &r, team, enemy, 80);
    assert(!g.pilot->rebirth && g.pilot->eliminated == 10 && g.pilot[j].comeback);
    assert(g.pilot[enemy].bases == 1 && g.pilot[enemy].damage == 63);
    assert(collector(&g, docks[1], 0) == -1);
    b->cash = 40;
    g.pilot[j].p = docks[0];
    assert(purchase(&g, &r, j) && b->hp == 10 && b->target == -1);
    abilities(&g, &r, j, (Order){.act = HOME});
    assert(lc_dist(g.pilot[j].p, b->at) < .001f);
    g.t += 300;
    survival(&g, &r, j);
    survival(&g, &r, 0);
    assert(!g.pilot->hp && b->hp == 11 && b->maximum == 60);
    b->hp = 59;
    g.t += 300;
    survival(&g, &r, 0);
    survival(&g, &r, j);
    assert(b->hp == 60);
    g.t += 300;
    survival(&g, &r, 0);
    assert(b->hp == 60);
    g.pilot[enemy].p = advance(b->at, (LcXZ){1, 0}, 8);
    siege(&g, &r, team, enemy, 1);
    retaliate(&g, &r, team);
    assert(g.bolts == 1 && g.bolt->turret);
    // A gravity kill before a same-tick shop purchase still costs the last life.
    r = arrange(&g, &j);
    b = &g.base[side(&g, 0)];
    b->cash = 50;
    b->hp = 0;
    g.pilot[0].hp = 2;
    g.pilot[j].p = docks[0];
    g.pilot[enemy].bombEnd = g.t;
    g.pilot[enemy].bomb = g.pilot[0].p;
    fields(&g, &r);
    assert(purchase(&g, &r, j) && b->hp == 10);
    survival(&g, &r, 0);
    assert(!g.pilot->hp && g.pilot->eliminated == g.t && !g.pilot->rebirth);
    g.t++;
    siege(&g, &r, side(&g, 0), enemy, 10);
    assert(g.pilot->eliminated == g.t - 1);
}
static void friendly_fire(void) {
    for (int friendly = 0; friendly <= 1; ++friendly) {
        Sector g;
        int j;
        LcRound r = arrange(&g, &j);
        g.friendly = friendly;
        int t = side(&g, 0);
        Pilot *p = g.pilot, *q = p + j;
        p->p = (LcXZ){0};
        q->p = (LcXZ){6, 0};
        g.base[t].at = (LcXZ){14, 0};
        Bolt b = {.owner = 0, .v = {60, 0}, .expires = 100};
        Hit h = trace(&g, &b, (LcXZ){20, 0}, 1);
        assert(h.kind == (friendly ? HULL : EMPTY));
        p->beam = (LcXZ){1, 0};
        p->beamEnd = 90;
        q->shield = 3;
        lasers(&g, &r, 0);
        lasers(&g, &r, 0);
        assert(q->hp == (friendly ? 1 : 3) && g.base[t].hp == (friendly ? 55 : 60));
        assert(!p->damage);
        p->bombEnd = g.t;
        p->bomb = (LcXZ){3, 0};
        fields(&g, &r);
        assert(p->hp == 1 && q->hp == (friendly ? 0 : 3) && p->v.x < 0);
        assert(friendly || q->v.x > 0);
        siege(&g, &r, t, 0, 100);
        assert(g.base[t].hp == (friendly ? 0 : 60) && !p->bases && !p->frags && !p->damage);
    }
}
static void outcome(void) {
    for (int kind = 0; kind < 5; kind++) {
        Sector g;
        int j;
        LcRound r = arrange(&g, &j);
        int t = side(&g, 0);
        int enemy = g.base[1 - t].owner;
        g.pilot[0].eliminated = 2;
        resolve(&g, &r);
        assert(r.winner == -1);
        g.t = END;
        if (kind == 0) {
            g.pilot[j].bases = 1;
            g.pilot[enemy].damage = 999;
        } else if (kind == 1) {
            g.pilot[0].damage = g.pilot[j].damage = 5;
            g.pilot[enemy].damage = 9;
        } else if (kind == 2) {
            g.base[1 - t].hp--;
        } else {
            g.t = 42;
            for (int i = 0; i < 4; i++) {
                if (i && (kind == 4 || i != j)) {
                    g.pilot[i].eliminated = 42;
                }
            }
            g.pilot[j].bases = 1;
        }
        resolve(&g, &r);
        assert(r.winners == g.teams.members[t] && r.place[0] == 1 && r.place[j] == 1 &&
               r.place[enemy] == 2);
    }
}
int main(void) {
    lobby();
    roster();
    economy();
    friendly_fire();
    outcome();
    for (unsigned n = 2; n <= 12; n += 2) {
        Sector g;
        LcRound r = {.count = n, .seed = 51, .dt = 1.f / 60, .winner = -1};
        LcSettings s = {.round.value = {1 + n / 2, (n / 2) % 2}};
        initialize(&g, &r, &(LcPregameContext){.settings = s});
        for (; r.winner < 0 && r.tick < END; r.tick++) {
            r.sound[0] = 0;
            step(&g, &r);
            if (r.tick % 60 == 0) {
                LcScene scene = {0};
                draw(&g, &r, &scene);
                assert(scene.plot.count < LC_STROKES);
            }
        }
        assert(r.winner >= 0 && r.winners == g.teams.members[side(&g, r.winner)]);
        printf("VoidWars Teams %u players, %d teams, %u ticks, winning seats %x\n", n, g.sides, r.tick,
               r.winners);
    }
    return 0;
}
