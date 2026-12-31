#include <assert.h>
#define LC_ENTRY rules
#include "game.c"
static Arena arena;
static void mounted_contacts(void) {
    LcRound r = {.count = 2, .dt = 1.f / 60, .time = 4, .winner = -1};
    memset(&arena, 0, sizeof arena);
    initialize(&arena, &r, NULL);
    Rider *p = arena.riders, *q = p + 1;
    assert(lc_segment_gap((V){0, -1}, (V){0, 1}, (V){-1, 0}, (V){1, 0}) == 0);
    assert(fabsf(lc_segment_gap((V){-1, 0}, (V){1, 0}, (V){2, 1}, (V){2, 1}) - sqrtf(2)) < .0001f);
    p->pos = (V){0, -1.1f};
    p->heading = 0;
    q->pos = (V){0, 1.1f};
    q->heading = LC_PI;
    contacts(&arena, &r);
    assert(p->hp == 3 && q->hp == 3);
    p->hp = q->hp = 0;
    q->pos = (V){.81f, -1.1f};
    q->heading = 0;
    contacts(&arena, &r);
    assert(!p->hp && !q->hp && p->drift.x < 0 && q->drift.x > 0);
    contacts(&arena, &r);
    assert(fabsf(p->drift.x + 2.4f) < .001f);
    p->disc = (Disc){.active = true, .pos = {0, 8}, .height = 1, .age = 2, .ignore = -1};
    p->recall = true;
    q->wall[0] = (Wall){{-5, 2}, {5, 2}, 0, 3};
    q->head = 1;
    projectile(&arena, &r, 0);
    assert(p->disc.blocked && !p->disc.pulling);
    q->tail = 1;
    projectile(&arena, &r, 0);
    assert(!p->disc.blocked && p->disc.pulling);
    assert(hull((LcVec){-1, .43f, .86f}, (LcVec){2, 0, 0}) > 1);
    assert(hull((LcVec){-1, .1f, .86f}, (LcVec){2, 0, 0}) < 1);
    Flight f = {.t = 2};
    course(&f, (LcVec){0, 55, 0}, (LcVec){0, 2, 0});
    assert(f.t <= 1 && f.normal.y < 0);
    memset(&arena, 0, sizeof arena);
    initialize(&arena, &r, NULL);
    for (int i = 0; i < 60; i++) {
        r.tick++;
        move(&arena, p, 0, &r, (Input){.held = RIGHT});
        equipment(p, (Input){0}, &r);
    }
    assert(p->pos.x > 0 && fabsf(p->heading + p->aim - LC_PI) < .001f);
    assert(fabsf(p->lean + 1) < .001f && fabsf(p->speed - 24) < .001f);
    drive(p, 0, &r, (Input){.pressed = ACTION, .held = ACTION});
    assert(fabsf(p->energy - .75f) < .001f && p->vertical == 9);
    drive(p, 0, &r, (Input){.held = ACTION});
    assert(fabsf(p->energy - .75f + r.dt) < .0001f);
    p->battery = .001f;
    p->raise = 1;
    equipment(p, (Input){.held = GUARD}, &r);
    assert(!p->guard && p->empty);
    equipment(p, (Input){0}, &r);
    assert(!p->empty);
}
static void crowded(void) {
    static Arena restored;
    static LcScene scene;
    LcRound r = {.count = 12, .winner = -1, .dt = 1.f / 60, .seed = 901};
    memset(&arena, 0, sizeof arena);
    initialize(&arena, &r, NULL);
    for (int i = 0; i < 120; i++) {
        r.tick++;
        r.time = r.tick * r.dt;
        step(&arena, &r);
    }
    memcpy(&restored, &arena, sizeof arena);
    LcRound again = r;
    for (int i = 0; i < 300; i++) {
        r.tick++;
        r.time = r.tick * r.dt;
        again.tick = r.tick;
        again.time = r.time;
        step(&arena, &r);
        step(&restored, &again);
        if (i % 30 == 0) {
            memset(&scene, 0, sizeof scene);
            draw(&arena, &r, &scene);
            assert(scene.props < 128 && scene.boxes <= LC_BOXES && scene.canvas.count < 256);
        }
    }
    assert(!memcmp(&restored, &arena, sizeof arena));
    assert(again.winner == r.winner);
    memset(&arena, 0, sizeof arena);
    r = (LcRound){.count = 1, .dt = 1.f / 60, .practice = true, .winner = -1};
    initialize(&arena, &r, NULL);
    for (int tick = 0; tick < 10; tick++) {
        step(&arena, &r);
    }
    assert(arena.riders->pos.z < 86 && r.winner == -1);
}
static void trail_test(void) {
    LcRound r = {.count = 2, .time = 1, .color = {0xffaa00, 0x00ffff}};
    LcScene s = {0};
    Arena *a = &arena;
    a->riders[1] = (Rider){.pos = {4, 3}, .head = 1, .wall = {{{2, 1}, {4, 3}, 0, .9f}}};
    s.eye = (LcVec){0, 2, -5};
    walls(a, &r, &s);
    assert(s.boxes >= 3 && s.radiance[0] && s.radiance[1]);
    r.time = 10;
    s = (LcScene){0};
    walls(a, &r, &s);
    assert(!s.boxes);
    memset(a, 0, sizeof *a);
    // Keep the connection to the rear wheel in profile, and keep the
    // chase camera clear when looking straight down the same trail.
    r.time = 1;
    a->riders[0] = (Rider){.head = 2, .wall = {{{0, -3}, {0, -1}, 0, .89f}, {{0, -1}, {0, 0}, 0, .99f}}};
    s.eye = (LcVec){6, 2, 0};
    walls(a, &r, &s);
    assert(s.boxes == 5 && s.box[1].size.y > 1);
    assert(fabsf(s.box[1].at.z + 2.19f) < .01f);
    s = (LcScene){.eye = {0, 2, -6}};
    walls(a, &r, &s);
    assert(s.boxes == 2 && s.box[1].at.y < .3f);
    memset(a, 0, sizeof *a);
}
int main(void) {
    trail_test();

    LcRound r = {.count = 2, .winner = -1, .dt = 1.f / 60, .time = 2, .tick = 120};
    Rider *p = arena.riders, *q = p + 1;
    p->energy = p->battery = 1;
    p->ram = -1;
    Wall w = {{-2, 0}, {2, 0}, 0, 0};
    assert(crossed((V){0, -1}, (V){0, 1}, 0, &w));
    assert(!crossed((V){0, -1}, (V){0, 1}, 2, &w));
    p->pos = (V){0, -.2f};
    q->wall[0] = w;
    q->head = 1;
    move(&arena, p, 0, &r, (Input){0});
    assert(p->hp == 1);
    move(&arena, p, 0, &r, (Input){.held = BOOST, .pressed = ACTION});
    assert(p->energy < .75f && p->speed > 24 && p->vertical > 0);
    hit(p, &r, 0, 2);
    assert(p->hp == 3);
    *p = (Rider){.ram = -1, .energy = 1, .battery = 1};
    *q = (Rider){.ram = -1, .pos = {0, 15}};
    for (int i = 0; i < 300; i++) {
        equipment(p, (Input){.held = THROW}, &r);
    }
    equipment(p, (Input){0}, &r);
    assert(p->disc.active && p->disc.v.z > 62 && p->charge == 0);
    p->disc.pos.z = 95.8f;
    projectile(&arena, &r, 0);
    assert(p->disc.v.z < 0);
    p->disc.pos.z = 5;
    p->disc.age = 1;
    p->recall = true;
    for (int i = 0; i < 15; i++) {
        projectile(&arena, &r, 0);
    }
    assert(!p->disc.active && p->thrown > 0);
    p->recall = false;
    p->disc = (Disc){.active = true, .pos = {0, 17}, .v = {0, -50}, .height = 1, .age = 2, .ignore = -1};
    q->guard = true;
    projectile(&arena, &r, 0);
    assert(q->hp == 0 && p->disc.v.z > 0);
    q->guard = false;
    p->disc.ignore = -1;
    p->disc.pos.z = 16;
    p->disc.v.z = -50;
    projectile(&arena, &r, 0);
    assert(q->hp == 2 && !p->disc.active);
    p->disc = (Disc){.active = true, .pos = {0, 15}, .height = 1, .age = 1};
    q->disc = p->disc;
    q->guard = true;
    q->hp = 0;
    projectile(&arena, &r, 0);
    assert(!p->disc.active && !q->disc.active && q->hp == 2 && arena.blast > 0);
    assert(p->respawn == 5 && q->respawn == 5);
    for (int i = 0; i < 299; i++) {
        equipment(p, (Input){0}, &r);
    }
    assert(p->respawn > 0);
    for (int i = 0; i < 2; i++) {
        equipment(p, (Input){0}, &r);
    }
    assert(p->respawn == 0);
    for (int side = 0; side < 4; side++) {
        V u = lc_forward(side * LC_PI / 2);
        q->hp = 0;
        p->disc = (Disc){.active = true,
                         .pos = lc_add(q->pos, lc_mul(u, side % 2 ? 1.1f : 2.1f)),
                         .v = lc_mul(u, -40),
                         .height = 1,
                         .age = 2,
                         .ignore = -1};
        projectile(&arena, &r, 0);
        assert(lc_dot(p->disc.v, u) > 0 && !q->hp);
    }
    p->disc = (Disc){.active = true, .pos = {0, 16}, .v = {0, -40}, .height = .1f, .age = 2, .ignore = -1};
    projectile(&arena, &r, 0);
    assert(!p->disc.active && q->hp == 2);
    p->heading = ramp_angle(0);
    p->lastPos = p->pos = ramp(0);
    for (int i = 0; i < 18; i++) {
        move(&arena, p, 0, &r, (Input){0});
    }
    assert(p->height > 3 && p->vertical > 0);
    r.time = 100;
    *p = (Rider){.ram = -1, .head = 2};
    p->wall[0].birth = 81;
    p->wall[1].birth = 89;
    projectile(&arena, &r, 0);
    assert(p->tail == 1);
    move(&arena, p, 0, &r, (Input){0});
    assert(p->speed > 24);
    LcScene charged = {0}, released = {0}, recovered = {0};
    bike(&charged, &r, 0, (V){0}, 0, 0, 0, 1);
    bike(&released, &r, 0, (V){0}, 0, 0, .36f, 0);
    bike(&recovered, &r, 0, (V){0}, 0, 0, 0, 0);
    assert(!strcmp(charged.actor[0].clip, "throw"));
    assert(!strcmp(released.actor[0].clip, "throw"));
    assert(fabsf(charged.actor[0].time - released.actor[0].time) < .00001f);
    assert(fabsf(charged.actor[0].time - .12f) < .00001f);
    assert(!strcmp(recovered.actor[0].clip, "ride"));
    mounted_contacts();
    crowded();
    return 0;
}
