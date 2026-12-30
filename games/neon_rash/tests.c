#include <assert.h>
#define LC_ENTRY rules
#include "game.c"
static Arena arena;
int main(void) {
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
    p->disc.life = 3;
    p->recall = true;
    for (int i = 0; i < 15; i++) {
        projectile(&arena, &r, 0);
    }
    assert(!p->disc.active && p->thrown > 0);
    p->recall = false;
    p->disc = (Disc){.active = true, .pos = {0, 17}, .v = {0, -50}, .height = 1, .life = 2, .ignore = -1};
    q->guard = true;
    projectile(&arena, &r, 0);
    assert(q->hp == 0 && p->disc.v.z > 0);
    q->guard = false;
    p->disc.ignore = -1;
    p->disc.pos.z = 16;
    p->disc.v.z = -50;
    projectile(&arena, &r, 0);
    assert(q->hp == 2 && !p->disc.active);
    p->disc = (Disc){.active = true, .pos = {0, 15}, .height = 1, .life = 1};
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
                         .pos = lc_add(q->pos, lc_mul(u, 2.3f)),
                         .v = lc_mul(u, -40),
                         .height = 1,
                         .life = 2,
                         .ignore = -1};
        projectile(&arena, &r, 0);
        assert(lc_dot(p->disc.v, u) > 0 && !q->hp);
    }
    p->disc =
        (Disc){.active = true, .pos = {0, 16}, .v = {0, -40}, .height = .22f, .life = 2, .ignore = -1};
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
    return 0;
}
