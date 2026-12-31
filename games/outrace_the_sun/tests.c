#include "game.c"
#include <assert.h>
static LcRound begin(Race *g, int n) {
    LcRound r = {.count = n, .dt = 1.f / 60, .seed = 404, .winner = -1, .inputActive = true};
    initialize(g, &r, NULL);
    g->t = 1;
    return r;
}
static void geometry(void) {
    assert(width(0) == 20 && width(FINISH) == 8);
    assert(fabsf(road(0, 0, FINISH).x) < .05f);
    assert(fabsf(lc_cast_rounded_box((LcVec){-4, 0, 0}, (LcVec){4, 0, 0}, (LcVec){1, 1, 1}, 1) - .5f) <
           1e-5f);
    assert(lc_cast_rounded_box((LcVec){-4, 1.9f, 1.9f}, (LcVec){8, 0, 0}, (LcVec){1, 1, 1}, 1) == 2);
    LcVec a = {0, 0, 0}, b = {2, 0, 0}, c = {0, 2, 0}, v = {0, 0, -2};
    assert(fabsf(lc_cast_triangle((LcVec){.3f, .5f, 1}, v, .1f, a, b, c) - .45f) < .001f);
    assert(lc_cast_triangle((LcVec){-.08f, .5f, 1}, v, .1f, a, b, c) < .5f);
    assert(lc_cast_triangle((LcVec){-.15f, .5f, 1}, v, .1f, a, b, c) > 1);
    Race g;
    begin(&g, 2);
    assert(g.orbs == 76 && g.hazards == 38);
    for (int j = 0; j < g.hazards; j++) {
        Danger d = g.hazard[j];
        assert(j == 0 || g.hazard[j - 1].at.z < d.at.z);
        assert(clear_lane(&g, d.at, d.ice));
    }
    printf("Highway %d orbs, %d hazards\n", g.orbs, g.hazards);
}
static void artwork(void) {
    Race g;
    LcRound r = begin(&g, 2);
    LcScene s = {0};
    g.car->yaw = .23f;
    g.car->spin = .75f;
    car(&g, &r, &s, 0);
    float yaw = s.prop[0].yaw;
    assert(s.props >= 6 && fabsf(yaw) > .1f);
    for (int i = 0; i < 4; i++) {
        LcProp wheel = s.prop[i + 2];
        LcVec delta = lc_vsub(wheel.at, s.prop[0].at);
        LcVec hub = local(lc_vmul(delta, 1 / scale), -yaw);
        assert(fabsf(hub.x - (i < 2 ? -.785f : .785f)) < .0001f);
        assert(fabsf(hub.z - (i % 2 ? 1.346f : -1.346f)) < .0001f);
        assert(fabsf(wheel.yaw - yaw + (i % 2 ? 0 : 1.5f * g.car->yaw)) < .0001f);
    }
    g.car->speed = 30;
    strcpy(r.sound, "test");
    step(&g, &r);
    assert((r.loops & 1) && !strcmp(r.loop[0].id, "motor"));
    assert(r.loop[0].pitch > 1 && r.loop[0].pitch < 1.3f);
}
static void powers(void) {
    Race g;
    LcRound r = begin(&g, 2);
    Car *p = g.car, *q = p + 1;
    p->p = (LcVec){0, 0, 60};
    q->p = (LcVec){0, 0, 61};
    rank_cars(&g);
    equip(&g, &r, 0, GHOST);
    equip(&g, &r, 1, GHOST);
    assert(top(&g, p, 1) == 69 && top(&g, q, 1) == 60);
    collisions(&g, &r);
    assert(!p->shove && !q->shove);
    g.t += 360;
    equip(&g, &r, 1, FIELD);
    collisions(&g, &r);
    assert(p->shove == -26 && q->bashes == 1);
    q->speed = 60;
    impact(&g, &r, 1, false);
    assert(q->speed == 48 && !q->flip);
    p->speed = 60;
    impact(&g, &r, 0, false);
    assert(p->speed == 27 && p->flip == g.t + 60);
    g.t += 60;
    p->p = (LcVec){0, 1.22f, 70};
    p->previous = (LcVec){0, 1.28f, 69};
    q->p = q->previous = (LcVec){0, 0, 71};
    launch(p, g.t - 80, 0, false);
    collisions(&g, &r);
    assert(p->chain == 1 && p->bounces == 1 && p->end[JUMP] > g.t + 110);
    q->p = q->previous = p->p = p->previous = (LcVec){0, 0, 200};
    p->p.z++;
    p->previous.z++;
    g.hazards = 1;
    g.hazard[0] = (Danger){.ice = true, .at = {0, 200}};
    hazards(&g, &r);
    assert(p->iceGain == .1f && fabsf(q->iceGain - .3f) < .00001f);
    int ends = p->ice;
    g.t++;
    hazards(&g, &r);
    assert(p->ice == ends);
}
static void weapons(void) {
    Race g;
    LcRound r = begin(&g, 2);
    Car *p = g.car, *q = p + 1;
    LcVec straight = {0, 0, -1};
    p->p = p->previous = (LcVec){0};
    q->p = q->previous = (LcVec){0, 0, 28};
    p->speed = q->speed = 60;
    equip(&g, &r, 0, HOOK);
    equip(&g, &r, 1, MISSILE);
    equip(&g, &r, 1, JUMP);
    shoot(&g, &r, 0, HOOK, straight, (LcXZ){0});
    for (int i = 0; i < 12; i++) {
        grapple(&g, &r, 0);
        g.t++;
    }
    assert(p->latches == 1 && p->end[MISSILE] == 601 && !q->end[MISSILE] && q->end[JUMP]);
    assert(fabsf(q->speed - 52.8f) < .001f && fabsf(p->speed - 67.2f) < .001f);
    shoot(&g, &r, 0, MISSILE, straight, (LcXZ){0, 19});
    assert(!p->shot.land);
    shoot(&g, &r, 0, MISSILE, straight, (LcXZ){0, 25});
    assert(p->shot.target[2].z == 37);
    g.t = p->shot.land;
    equip(&g, &r, 0, MISSILE);
    assert(!armed(p, g.t, MISSILE) && armed(p, g.t + 1, MISSILE));
    missile(&g, &r, 0);
    assert(p->hits == 1 && q->flip > g.t);
    r = begin(&g, 2);
    p->p = (LcVec){0};
    q->p = q->previous = (LcVec){10, 0, 0};
    equip(&g, &r, 0, HOOK);
    p->end[HOOK] = 5;
    shoot(&g, &r, 0, HOOK, straight, (LcXZ){0});
    for (int i = 0; i < 27; i++) {
        grapple(&g, &r, 0);
        g.t++;
    }
    assert(p->tries == 1 && p->rearm == 48 && p->end[HOOK] == 228);
    g.t = p->rearm;
    g.hazards = 1;
    g.hazard[0] = (Danger){.at = {0, 42}};
    shoot(&g, &r, 0, HOOK, straight, (LcXZ){0});
    for (int i = 0; i < 18; i++) {
        grapple(&g, &r, 0);
        g.t++;
    }
    assert(p->latches && p->plus == 12 && p->cable.other < 0);
    assert(fabsf(height(p, p->cable.latched + 45) - 7.5f) < .0001f);
}
static void controls_and_finish(void) {
    Race g;
    LcRound r = begin(&g, 2);
    Car *p = g.car;
    r.pointer = (LcPointer){.x = .5f, .y = .43f, .inside = true};
    equip(&g, &r, 0, MISSILE);
    equip(&g, &r, 0, HOOK);
    r.pressed = PRIMARY;
    input(&g, &r);
    assert(g.aiming == MISSILE && g.aimOK && !p->shot.land);
    r.pressed = 0;
    r.released = PRIMARY;
    r.pointer.inside = false;
    input(&g, &r);
    assert(!g.aiming && !p->shot.land && p->end[MISSILE]);
    r.pressed = SECONDARY;
    r.released = 0;
    r.pointer.inside = true;
    input(&g, &r);
    assert(g.aiming == HOOK);
    r.released = SECONDARY;
    r.pressed = 0;
    input(&g, &r);
    assert(p->cable.flying && p->end[MISSILE]);
    r.pressed = PRIMARY;
    r.released = 0;
    input(&g, &r);
    r.pressed = 0;
    r.released = PRIMARY;
    input(&g, &r);
    assert(p->shot.land == 70);
    g.t = 4200;
    p->p.z = FINISH + .75f;
    p->previous.z = FINISH - .25f;
    p->checkpoint = 42;
    validate_progress(&g, &r, 0);
    assert(fabs(p->finish - 4199.25 / 60) < .00001 && p->checkpoint == 43);
    finish(&g, &r);
    assert(r.winner == -1);
    g.t = DEADLINE;
    finish(&g, &r);
    assert(r.winner == 0);
    r = begin(&g, 2);
    g.t = DEADLINE;
    g.car[1].p.z = 50;
    finish(&g, &r);
    assert(r.winner == 1 && r.place[1] == 1 && r.place[0] == 2);
    assert(!strcmp(r.stats[0].cell[0], "DNF"));
    lc_place(&r, 0, 3);
    lc_stat(&r, 0, 4, "ignored", "invalid");
    lc_stat(&r, LC_PLAYERS, 1, "ignored", "invalid");
    assert(r.place[0] == 2 && !strcmp(r.stats[1].label, "Pickups"));
}
int main(void) {
    controls_and_finish();
    geometry();
    artwork();
    powers();
    weapons();
    for (int n = 1; n <= 12; n += n == 1 ? 1 : 5) {
        Race g;
        LcRound r = begin(&g, n);
        r.practice = n == 1;
        g.clean = r.practice;
        for (; r.winner < 0 && r.tick < DEADLINE; r.tick++) {
            r.sound[0] = 0;
            step(&g, &r);
            for (int i = 0; i < n; i++) {
                Car *p = g.car + i;
                assert(isfinite(p->p.x + p->p.y + p->p.z + p->speed));
                assert(p->p.z >= p->previous.z - .001f && fabsf(p->p.x) <= width(p->p.z));
            }
        }
        assert(r.winner >= 0 && r.rank > 0);
        if (n == 1) {
            assert(fabs(g.car[0].finish - 71.85) < .01);
        }
        printf("Outrace %d cars, local %.2f, best %.2f, winner %d\n", n, g.car[0].finish,
               g.car[r.winner].finish, r.winner);
    }
    return 0;
}
