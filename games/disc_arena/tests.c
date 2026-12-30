#include "game.c"
#include <assert.h>
static LcRound start_match(Arena *a, unsigned count) {
    LcRound r = {.count = count, .winner = -1, .seed = 85, .dt = 1.f / 60, .inputActive = true};
    initialize(a, &r, NULL);
    return r;
}
static void court_tests(void) {
    Contact wall = cast((LcVec){0, 1, 17}, (LcVec){0, 0, 2}, .36f);
    assert(fabsf(wall.t - .32f) < .0001f && wall.normal.z == -1);
    Contact block = cast((LcVec){2.51f, .55f, 0}, (LcVec){0, 0, -5}, .36f);
    assert(block.t < .28f && block.normal.z == 1);
    assert(!sight((LcVec){2.51f, .55f, 0}, (LcVec){2.51f, .55f, -7}, .08f));
    assert(sight((LcVec){0, 1, 0}, (LcVec){0, 1, -10}, .08f));
    assert(cast((LcVec){0, 9, 0}, (LcVec){0, 7, 0}, .36f).normal.y < 0);
    LcVec corner = {17.22f, 4, 6.85f}, rise = {0, 14, 0};
    Contact c = cast(corner, rise, disc_radius);
    assert(c.t > 1.f / 14 && c.t < .4f && c.normal.y < 0 && c.normal.x < 0);
    assert(fabsf(vault(along(corner, rise, c.t), disc_radius)) < .0001f);
    assert(fabsf(lc_ion_decay(36, 3)) < .001f && lc_ion_decay(36, 2.8f) > 0);
    assert(fabsf(lc_vlength(lc_ion_return((LcVec){0, 0, 24}, (LcVec){1, 0, 1}, 1.f / 60)) - 22) < .001f);
}
static void movement(void) {
    LcRound r = {.time = .375f, .count = 1};
    for (int k = 1; k <= 2; k++) {
        LcScene s = {0};
        Runner runner = {.speed = {4 * k, 0}, .thrown = 12, .grounded = true};
        show_player(&runner, &r, &s, 0);
        assert(s.upperBody == 1 && !strcmp(s.blend[0].clip, "serve"));
        assert(!strcmp(s.actor[0].clip, k == 1 ? "walk" : "run") && s.actor[0].time == r.time);
    }
    Runner p = {.grounded = true, .p = {0, 0, 1}, .battery = 1};
    float dt = 1.f / 60;
    acrobatics(&p, (Intent){.jump = true}, dt);
    for (int j = 0; j < 18; j++) {
        acrobatics(&p, (Intent){0}, dt);
    }
    assert(p.p.y > 1 && p.p.y < 1.07f && !p.grounded);
    acrobatics(&p, (Intent){.jump = true}, dt);
    assert(p.flip == 33);
    acrobatics(&p, (Intent){.jump = true}, dt);
    assert(p.flip == 32);
    for (int j = 0; j < 55; j++) {
        acrobatics(&p, (Intent){0}, dt);
    }
    assert(p.grounded);
    acrobatics(&p, (Intent){.roll = 1}, dt);
    for (int j = 0; j < 35; j++) {
        acrobatics(&p, (Intent){.roll = j == 31 ? -1 : 0}, dt);
    }
    assert(fabsf(p.p.x - 6) < .001f);
    acrobatics(&p, (Intent){0}, dt);
    assert(p.rollSign == -1 && p.roll == ROLL);
}
static void launch_tests(void) {
    Arena a;
    LcRound r = start_match(&a, 2);
    Runner *p = a.runner;
    place(p, 0, (LcXZ){0, 5}, false);
    p->pitch = 0;
    for (int j = 0; j < 301; j++) {
        equipment(p, (Intent){.charge = true, .guard = true}, &r, 0);
    }
    assert(p->charge == 1 && p->guard);
    Intent fire = {.fire = true, .pull = true};
    equipment(p, fire, &r, 0);
    travel_disc(&a, &r, 0, fire);
    assert(p->shield == 12);
    assert(p->committed && !p->guard && p->disc.stage == HELD);
    for (int j = 0; j < 12 && p->disc.stage == HELD; j++) {
        equipment(p, (Intent){0}, &r, 0);
        travel_disc(&a, &r, 0, (Intent){.pull = true});
    }
    assert(p->disc.stage == AIR && fabsf(lc_vlength(p->disc.v) - 63) < .001f && p->disc.locked);
    travel_disc(&a, &r, 0, (Intent){.pull = true});
    assert(!p->disc.pulling);
    travel_disc(&a, &r, 0, (Intent){0});
    travel_disc(&a, &r, 0, (Intent){.pull = true});
    assert(p->disc.pulling);
    p->p = (LcVec){3.064f, 0, -1};
    p->disc.p = (LcVec){2.515f, 1, -8};
    travel_disc(&a, &r, 0, (Intent){.pull = true});
    assert(p->disc.blocked && !p->disc.pulling);
}
static void contact_tests(void) {
    Arena a;
    LcRound r = start_match(&a, 3);
    Runner *p = a.runner, *q = p + 1;
    place(p, 0, (LcXZ){0, 3}, false);
    place(q, 1, (LcXZ){0, -3}, false);
    q->pitch = 0;
    q->guard = true;
    Disc *d = &p->disc;
    *d = (Disc){.stage = AIR, .p = {0, 1.05f, -1.3f}, .v = {0, 0, -63}, .budget = -1};
    travel_disc(&a, &r, 0, (Intent){0});
    assert(d->credit == 1 && d->v.z > 0 && d->hazard && !q->dead && q->blocks == 1);
    for (int j = 0; j < 6 && !p->dead; j++) {
        travel_disc(&a, &r, 0, (Intent){0});
    }
    assert(p->dead && q->halves == 2);
    respawn(&a, 0, &r);
    assert(p->protect == 120 && !knock_out(&a, &r, 0));
    p->protect = 0;
    *d = (Disc){.stage = AIR, .p = middle(p), .v = {0, 0, -25}, .budget = -1, .hazard = true};
    travel_disc(&a, &r, 0, (Intent){0});
    assert(p->halves == -2 && p->dead);
    for (int j = 0; j < 3; j++) {
        score(&a, &r, 1, 0, false);
    }
    assert(knock_out(&a, &r, 1));
    respawn(&a, 1, &r);
    assert(q->bestCombo == 4 && !q->combo);
    r.practice = true;
    r.count = LC_PLAYERS;
    initialize(&a, &r, NULL);
    for (unsigned i = 0; i < r.count; i++) {
        for (unsigned j = 0; j < i; j++) {
            assert(lc_dist(lc_xz(p[i].p), lc_xz(p[j].p)) > 1);
        }
    }
    place(p, 0, (LcXZ){0, 17.4f}, false);
    p->committed = true;
    p->yaw = LC_PI;
    launch(p, &r, 0, (Intent){0});
    assert(p->disc.stage == AIR && p->disc.p.z <= 17.64f);
    r = start_match(&a, 3);
    a.runner[2].p = (LcVec){0};
    p->disc = (Disc){.stage = AIR, .previous = {-1, 1, 0}, .p = {.1f, 1, 0}, .v = {60, 0, 0}};
    q->disc = (Disc){.stage = AIR, .previous = {1, 1, 0}, .p = {-.1f, 1, 0}, .v = {-60, 0, 0}, .credit = 1};
    clashes(&a, &r);
    assert(p->halves == 1 && q->halves == 1 && a.runner[2].dead && p->disc.delay == 300);
    for (int j = 0; j < 300; j++) {
        travel_disc(&a, &r, 0, (Intent){0});
    }
    assert(p->disc.stage == HELD && finalists(&a, &r) == 2 && a.leaders == 3 && r.pointScale == 2);
}
int main(void) {
    court_tests();
    movement();
    launch_tests();
    contact_tests();
    for (unsigned n = 2; n <= LC_PLAYERS; n += 2) {
        Arena a;
        LcRound r = start_match(&a, n);
        int kills = 0;
        for (; r.tick < 7800 && r.winner < 0; r.tick++) {
            r.time = r.tick * r.dt;
            r.sound[0] = 0;
            r.pressed = !(r.tick % 150) ? THROW : 0;
            r.held = r.tick % 150 < 70 ? THROW : RECALL;
            r.released = r.tick % 150 == 70 ? THROW : 0;
            step(&a, &r);
            for (unsigned i = 0; i < n; i++) {
                Runner *p = a.runner + i;
                assert(isfinite(lc_vlength(p->p) + lc_vlength(p->disc.p)) && p->p.y >= 0 &&
                       p->battery >= 0 && p->battery <= 1);
            }
        }
        for (unsigned i = 0; i < n; i++) {
            kills += a.runner[i].kills;
        }
        assert(r.winner >= 0 && r.tick >= 5760 && r.rank > 0 && r.winners == a.leaders);
        printf("Disc Arena %u seats, %u ticks, %d kills\n", n, r.tick, kills);
    }
}
