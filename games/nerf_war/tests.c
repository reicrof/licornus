#include "game.c"
#include <assert.h>
static LcRound begin(Match *g, int n) {
    LcRound r = {.count = n,
                 .dt = 1.f / 60,
                 .seed = 193,
                 .winner = -1,
                 .inputActive = true,
                 .capabilities = LC_MOVE};
    initialize(g, &r, NULL);
    return r;
}
static void place(Player *p, float x, float z) {
    p->body.x = x;
    p->body.distance = -z;
    p->previous = (LcXZ){x, z};
    p->yaw = p->initial = p->pitch = 0;
}
static void movement(void) {
    Match g;
    LcRound r = begin(&g, 2);
    Player *p = g.player;
    place(p, 6, 8.38f);
    r.practice = true;
    r.held = BOOST;
    step(&g, &r);
    assert(fabsf(position(p).z - 8.351f) < .00001f);
    r.held = BOOST | RIGHT;
    step(&g, &r);
    assert(position(p).x > 6.07f && position(p).z >= 8.35099f);
    r.held = GUARD;
    step(&g, &r);
    assert(position(p).z > 8.45f);
    LcXZ out = recover((LcXZ){6, 6}, 15.65f, .351f);
    assert(clear(out, .35f));
    Contact c = solid_hit((LcVec){0, 1, 0}, (LcVec){17, 0, 0}, foam);
    assert(c.kind == WALL && c.normal.x == -1 && fabsf(c.time * 17 - 15.945f) < .001f);
    g.count = 1;
    g.darts[0] = (Dart){.at = {15.8f, 1, 0}, .v = {30, 0, 0}, .flying = true};
    projectiles(&g, &r);
    assert(g.darts->spent && g.darts->v.x < 0 && g.darts->at.y > .9f);
    bool rebound = false;
    for (int j = 0; j < 180; j++) {
        g.tick++;
        projectiles(&g, &r);
        assert(g.darts->at.y >= foam - .0001f);
        rebound |= g.darts->v.y > 0 && g.darts->at.y < .1f;
    }
    assert(rebound && !g.darts->flying && g.darts->at.x < 15.9f);
    assert(g.prints.sequence == 1 && g.prints.ring[0].kind == LC_DART_WALL);
    assert(fabsf(g.prints.ring[0].at.x - 16) < .002f && sinf(g.prints.ring[0].rotation) < -.99f);
    LcVec relative = {.6f, .9f, 0};
    assert(lc_cast_capsule(relative, (LcVec){-1, 0, 0}, .405f, .35f, 1.45f) < .2f);
    assert(lc_cast_capsule((LcVec){0, 1.9f, 0}, (LcVec){0, -.2f, 0}, .405f, .35f, 1.45f) < .23f);
}
static void ammo(void) {
    Match g;
    LcRound r = begin(&g, 2);
    g.count = 0;
    Player *p = g.player, *q = p + 1;
    place(p, 0, 1);
    place(q, 0, 0);
    assert(fire(&g, &r, 0) && !p->loaded && !fire(&g, &r, 0));
    for (int i = 0; i < 2; i++) {
        g.tick++;
        projectiles(&g, &r);
    }
    assert(p->score == 1 && q->loaded && g.darts[0].spent && g.count == 1);
    while (g.darts->flying && g.tick < 180) {
        g.tick++;
        projectiles(&g, &r);
    }
    assert(p->score == 1 && !g.darts->flying);
    place(p, g.darts[0].at.x, g.darts[0].at.z);
    g.darts->ready = g.tick + 1;
    collect(&g, &r);
    assert(!p->loaded);
    g.tick++;
    collect(&g, &r);
    assert(p->loaded && p->reload == g.tick + 27 && !g.count);
    g.tick += 26;
    assert(!fire(&g, &r, 0));
    g.tick++;
    assert(fire(&g, &r, 0));
    place(p, 0, 1);
    place(q, 0, 0);
    g.count = 0;
    p->weapon = DOUBLE;
    assert(fire(&g, &r, 0) && g.count == 12);
    g.tick++;
    projectiles(&g, &r);
    assert(p->score == 2 && g.added == 12 && g.attack[0].victims == 2);
    g.tick += 26;
    r.practice = true;
    step(&g, &r);
    assert(!p->weapon);
    p->loaded = true;
    p->weapon = GRENADE;
    p->yaw = LC_PI / 2;
    place(q, -14, 0);
    int t = g.tick;
    assert(fire(&g, &r, 0) && g.attack[1].fuse == t + 90);
    while (g.tick < t + 89) {
        step(&g, &r);
    }
    assert(g.count == 12 && p->loaded && !p->weapon);
    assert(g.attack[1].v.x < 0);
    step(&g, &r);
    assert(g.count == 36 && g.added == 36);
    for (int i = 12; i < 36; i++) {
        assert(g.darts[i].v.y >= 0 && g.darts[i].v.y <= 15);
    }
}
static void order_and_power(void) {
    Match g;
    LcRound r = begin(&g, 3);
    Player *p = g.player;
    p[0].score = p[1].score = p[2].score = 4;
    p[0].last = 45;
    p[1].last = p[2].last = 40;
    int order[LC_PLAYERS];
    standings(&g, order);
    assert(order[2] == 0 && p[order[0]].order < p[order[1]].order);
    g.tick = 599;
    spawn(&g, &r);
    assert(!g.stock);
    g.tick++;
    spawn(&g, &r);
    assert(g.stock == 1 && g.next >= 1080 && g.next <= 1320);
    LcXZ pick = g.pickup[0].at;
    place(p, pick.x, pick.z);
    place(p + 1, pick.x, pick.z);
    collect(&g, &r);
    assert(!g.stock && p->weapon && !p[1].weapon);
    g.stock = 2;
    g.pickup[1] = g.pickup[0] = (Pickup){pick, GRENADE, 1000};
    collect(&g, &r);
    assert(g.stock == 1 && p[1].weapon == GRENADE);
    g.tick = 1000;
    collect(&g, &r);
    assert(!g.stock);
}
int main(void) {
    movement();
    ammo();
    order_and_power();
    Match grip;
    LcRound check = begin(&grip, 2);
    grip.player[1].reload = 20;
    LcScene sample = {0};
    draw(&grip, &check, &sample);
    assert(!strcmp(sample.actor[1].clip, "reload_idle"));
    grip.player[1].body.moving = true;
    grip.player[1].swap = 8;
    memset(&sample, 0, sizeof sample);
    draw(&grip, &check, &sample);
    assert(!strcmp(sample.actor[1].clip, "swap_run"));
    Match g;
    LcScene s = {0};
    LcRound r = begin(&g, 12);
    g.count = DARTS;
    draw(&g, &r, &s);
    assert(s.copies == DARTS - 1 && s.props < 128);
    assert(!lc_prop_copy(&s, 128, (LcVec){0}, 0, 0));
    for (int k = 0; k < 300; k++) {
        lc_prop_copy(&s, 0, (LcVec){0}, 0, 0);
    }
    assert(s.copies == 256);
    memset(&s, 0, sizeof s);
    for (int i = 0; i < DARTS; i++) {
        g.darts[i].flying = true;
        g.darts[i].v = (LcVec){.5f, 1, -2};
    }
    draw(&g, &r, &s);
    assert(s.copies == DARTS - 1 && s.copy[0].pitch > 0);
    assert(!lc_sound_at(&r, "shot", (LcVec){0}, 30, 2));
    assert(!lc_sound_at(&r, "shot", (LcVec){NAN, 0, 0}, 2, 30));
    assert(lc_sound_at(&r, "shot", (LcVec){0}, 2, 30));
    assert(r.sources == 1);
    for (int n = 2; n <= 12; n += 5) {
        r = begin(&g, n);
        Match checkpoint = {0};
        LcRound saved = {0};
        for (; r.tick < END; r.tick++) {
            if (r.tick == END / 2) {
                checkpoint = g;
                saved = r;
            }
            r.time = r.tick * r.dt;
            r.sound[0] = 0;
            r.sources = 0;
            r.pressed = (r.tick % 20 == 0) ? ACTION : 0;
            step(&g, &r);
            int total = g.count;
            for (int j = 0; j < n; j++) {
                total += g.player[j].loaded;
                assert(clear(position(g.player + j), .349f));
            }
            assert(total == n + 20 + g.added && g.count <= DARTS);
            for (int j = 0; j < g.count; j++) {
                if (!g.darts[j].flying) {
                    assert(clear(lc_xz(g.darts[j].at), foam - .001f));
                }
            }
        }
        assert(r.winner >= 0 && r.rank > 0 && r.place[r.winner] == 1);
        for (; saved.tick < END; saved.tick++) {
            saved.time = saved.tick * saved.dt;
            saved.sound[0] = 0;
            saved.sources = 0;
            saved.pressed = saved.tick % 20 == 0 ? ACTION : 0;
            step(&checkpoint, &saved);
        }
        assert(r.winner == saved.winner && r.seed == saved.seed && g.count == checkpoint.count);
        for (int i = 0; i < n; i++) {
            assert(saved.points[i] == r.points[i] && saved.place[i] == r.place[i]);
            assert(!lc_dist(position(g.player + i), position(checkpoint.player + i)));
        }
        printf("Nerf War %d players, %d specials, %d extra darts, winner %d scored %d\n", n, g.used,
               g.added, r.winner, g.player[r.winner].score);
    }
    return 0;
}
