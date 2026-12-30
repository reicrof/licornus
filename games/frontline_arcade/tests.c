#include "game.c"
#include <assert.h>

static void setup(Battle *g, LcRound *r, int n) {
    *r = (LcRound){.count = n, .winner = -1, .inputActive = true, .seed = 77532};
    initialize(g, r, NULL);
    g->tick = 1;
}
static void protection(void) {
    Battle g;
    LcRound r;
    setup(&g, &r, 1);
    Soldier *p = g.p;
    Input roll = {.move = {1, 0}, .pressed = ROLL | GREN | FIRE, .fire = true};
    for (int k = 0; k < 18; k++) {
        player(&g, &r, 0, roll);
        hurt(&g, &r, 0, 1);
        assert(p->hp == 5 && p->mag == 5 && p->grenades == 2);
    }
    assert(fabsf(p->pos.x - 3) < .0001f && p->recover == 103);
    for (int k = 0; k < 102; k++) {
        player(&g, &r, 0, (Input){.move = {1, 0}, .pressed = ROLL});
    }
    assert(!p->roll && p->recover == 1 && lc_length(p->pos) <= 7.401f);
    player(&g, &r, 0, roll);
    assert(p->roll == 17);
    for (int k = 0; k < 18; k++) {
        player(&g, &r, 0, (Input){0});
    }
    p->streak = 5;
    p->points = 80;
    LcXZ pos = p->pos;
    hurt(&g, &r, 0, 5);
    assert(p->down == 180 && p->points == 60 && !p->streak && !p->hp);
    for (int k = 0; k < 180; k++) {
        player(&g, &r, 0, (Input){.move = {1, 0}});
    }
    assert(p->immune == 90 && p->hp == 5 && lc_dist(p->pos, pos) == 0);
}
static void arsenal(void) {
    Battle g;
    LcRound r;
    setup(&g, &r, 1);
    Soldier *p = g.p;
    for (int k = 0; k < 5 * 57; k++) {
        player(&g, &r, 0, (Input){.fire = true});
    }
    assert(!p->mag && g.shots == 5);
    player(&g, &r, 0, (Input){0});
    assert(p->reload == 120 && p->clip);
    for (int k = 0; k < 120; k++) {
        player(&g, &r, 0, (Input){0});
    }
    assert(p->mag == 5 && !p->reload);
    p->mag = 2;
    player(&g, &r, 0, (Input){.pressed = RELOAD});
    for (int k = 0; k < 51; k++) {
        player(&g, &r, 0, (Input){0});
    }
    assert(p->mag == 3 && p->reload == 51);
    player(&g, &r, 0, (Input){.pressed = FIRE | GREN, .aim = {30, 0}});
    assert(!p->reload && p->mag == 2 && p->grenades == 1);
    assert(fabsf(lc_dist(g.blast[0].at, p->pos) - 18) < .0001f);
    for (int k = 0; k < 600; k++) {
        player(&g, &r, 0, (Input){0});
    }
    assert(p->grenades == 2);
    for (int w = SMG; w <= LEWIS; w++) {
        equip(p, w);
        g.shots = 0;
        fire(&g, &r, 0);
        assert(g.shots == (w == SHOTGUN ? 6 : 1) && p->mag == 2);
        for (int k = 0; k < 600; k++) {
            player(&g, &r, 0, (Input){0});
        }
        assert(!p->gun && !p->heat);
    }
}
static void contact(void) {
    Battle g;
    LcRound r;
    setup(&g, &r, 1);
    Soldier *p = g.p;
    Enemy *e = g.enemy;
    *e = (Enemy){.maxSpeed = 3, .pos = {0, 6}};
    Input in = {.aim = {0, 10}, .pressed = STAB};
    player(&g, &r, 0, in);
    assert(e->death && p->points == 15 && p->kills == 1);
    p->streak = 4;
    equip(p, LEWIS);
    e->death = 0;
    e->type = BOMBER;
    kill_enemy(&g, &r, e, 0, true);
    assert(p->points == 100 && p->best == 5 && combo(10) == 3 && combo(20) == 4);
    int hp = p->hp;
    Blast blast = {.at = p->pos, .owner = 0};
    detonate(&g, &r, &blast);
    assert(p->hp == hp);
    blast.owner = -1;
    detonate(&g, &r, &blast);
    assert(p->hp == hp - 2);
    p->immune = 0;
    Bullet b = {.owner = -1, .pos = {1, 4.4f}, .delta = {0, .3f}};
    assert(!hit(&g, &r, &b) && !hit(&g, &r, &b) && p->suppression == .22f);
    b.pos = p->pos;
    assert(hit(&g, &r, &b) && p->hp == hp - 3);
    e->death = 0;
    Enemy *f = e + 1;
    *f = *e;
    f->pos.z = 5.5f;
    b = (Bullet){.owner = 0, .pos = p->pos, .delta = {0, 2}};
    assert(hit(&g, &r, &b) && f->death && !e->death);
    for (int j = 0; j < 2; j++) {
        *e = (Enemy){.maxSpeed = 3,
                     .range = 22,
                     .fire = 10,
                     .type = j ? SHOOTER : BOMBER,
                     .edge = .25,
                     .pos = {0, 10}};
        for (int k = 0; k < 180; k++) {
            attack(&g, &r, e);
        }
        assert(e->assault && lc_length(e->pos) < 8);
    }
}
static void waves(void) {
    static LcScene s;
    for (int n = 1; n <= 10; n += 3) {
        Battle g;
        LcRound r;
        setup(&g, &r, n);
        g.tick = 0;
        assert(g.radius == fminf(8 * sqrtf(n), 20));
        int directions = 0;
        bool bomb = false, rush = false, smg = false;
        for (int tick = 1; tick <= LAST + SUMMARY; tick++) {
            r.sound[0] = 0;
            r.tick = tick;
            step(&g, &r);
            assert(g.shots < SHOTS && g.blasts < BLASTS);
            if (tick == 1800 || tick == 3600) {
                assert(g.drops == (n + 1) / 2 && g.crate[0].time == 329);
            }
            if (tick == 2700) {
                assert(g.shell > 0);
            }
            if (tick == LAST) {
                assert(r.winner == -1);
            }
            int total = 0;
            for (int i = 0; i < g.slots; i++) {
                Enemy *e = g.enemy + i;
                if (!alive(e)) {
                    continue;
                }
                total++;
                bomb |= e->type == BOMBER;
                rush |= e->type == CHARGER;
                smg |= e->smg;
                directions |= 1 << ((e->pos.x > 0) + 2 * (e->pos.z > 0));
            }
            assert(total <= g.cap);
            if (tick < 1800) {
                assert(!rush && !smg);
            }
            if (tick < 3600) {
                assert(!bomb);
            }
            if (!(tick % 120)) {
                memset(&s, 0, sizeof s);
                draw(&g, &r, &s);
                assert(s.extras <= 62 && s.props < 128 && s.canvas.count < 256);
            }
            if (tick == 4100) {
                Battle a = g, copy = g;
                LcRound past = r, again = r;
                for (int j = 0; j < 135; j++) {
                    step(&a, &past);
                    step(&copy, &again);
                }
                assert(!memcmp(&a, &copy, sizeof a));
            }
        }
        assert(r.winner >= 0 && r.place[r.winner] == 1 && directions == 15);
        if (n == 10) {
            assert(bomb && rush && smg);
        }
    }
}
static void camera_and_crowd(void) {
    static LcScene s;
    Battle g;
    LcRound r;
    setup(&g, &r, 10);
    r.pointer = (LcPointer){.x = .72f, .y = .312f, .inside = true};
    Input in = controls(&g, &r);
    draw(&g, &r, &s);
    float x, y;
    assert(lc_project(&s, lc_xyz(in.aim, 0), &x, &y));
    assert(fabsf(x - 1280 * r.pointer.x) < .001f && fabsf(y - 720 * r.pointer.y) < .001f);
    assert(!lc_extra(&s, LC_PLAYERS, (LcVec){0}, 0, 1, "idle", 0));
    for (int i = 0; i < 64; i++) {
        assert(lc_extra(&s, CROWD, (LcVec){0}, 0, 1, "standing", 1));
    }
    assert(!lc_extra(&s, 1, (LcVec){0}, 0, 1, "standing", 1));
    r.practice = true;
    initialize(&g, &r, NULL);
    assert(g.radius == 8 && g.n == 1 && g.cap == 4);
    for (int i = 0; i < 240; i++) {
        step(&g, &r);
    }
    assert(g.drops == 1);
    g.p->pos = g.crate[0].at;
    g.crate[0].time = 1;
    supplies(&g, &r);
    assert(!g.drops && g.p->power == 600 && g.p->gun);
}
static void experiments(void) {
    for (int mask = 0; mask < 4; mask++) {
        Battle g;
        LcRound r = {.count = 8, .seed = 91, .winner = -1};
        LcPregameContext c = {0};
        c.settings.round.value[0] = mask & 1;
        c.settings.round.value[1] = (mask >> 1) & 1;
        initialize(&g, &r, &c);
        g.tick = 50;
        for (int k = 0; k < 7; k++) {
            g.enemy[k] = (Enemy){.maxSpeed = 2, .pos = {.2f * k, 0}, .dir = {1, 0}};
        }
        plant(&g, 0, (LcXZ){0}, (LcXZ){.6f, 0}, true);
        plant(&g, 0, (LcXZ){.6f, 0}, (LcXZ){1, 0}, true);
        detonate(&g, &r, &(Blast){.owner = 0});
        assert(g.p->kills == 7);
        LcScene s = {0};
        draw(&g, &r, &s);
        assert(s.sand.sequence == ((mask & 1) ? 2 : 0));
        assert(s.marks.sequence == ((mask & 1) ? 0 : 1));
        if (!(mask & 1)) {
            assert(s.groundProp && s.marks.ring[0].kind == LC_SCORCH);
        }
        if (mask & 1) {
            assert(!s.sand.contacts[0].impact && s.sand.contacts[1].impact);
        }
        assert(s.falling == ((mask & 2) ? 0xf00 : 0));
        // Camera motion cannot reassign the limited set of bodies.
        g.focus = (LcXZ){40, 40};
        s = (LcScene){0};
        draw(&g, &r, &s);
        assert(s.falling == ((mask & 2) ? 0xf00 : 0));
    }
}
int main(void) {
    experiments();
    protection();
    arsenal();
    contact();
    waves();
    camera_and_crowd();
    return 0;
}
