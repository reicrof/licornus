#include "game.c"
#include <assert.h>

static Siege duel(int stage, int heroSlot) {
    Siege g = {.n = 2, .heroes = 1, .finish = -1, .view.pan = 24};
    level(&g, stage);
    g.player[0] = (Player){.hero = -1, .coins = 5};
    g.player[1].hero = heroSlot;
    respawn(&g, 1);
    camera(&g, true);
    return g;
}

static void placement(void) {
    Siege g = duel(0, RED);
    LcRound r = {.count = 2, .inputActive = true, .winner = -1};
    View *v = &g.view;
    assert(card_at(v, 20, 150) == GOOMBA);
    assert(card_at(v, 134, 150) == 0);
    for (int k = 0; k < 5; k++) {
        r.pointer = (LcPointer){.inside = true, .x = .5, .y = .2, .wheel = -1};
        local(&g, &r);
    }
    assert(card_at(v, 1230, 150) == CANNON);
    v->tray = 0;
    assert(allowed(&g, 0, GOOMBA, (Point){10, 2}) == PROTECTED);
    assert(allowed(&g, 0, PLANT, (Point){14.5f, 4}) == SUPPORT);
    assert(allowed(&g, 0, BOSS, (Point){14.5f, 2}) == POOR);
    r.pressed = DEPLOY;
    r.pointer = (LcPointer){.inside = true, .x = .05, .y = .2};
    local(&g, &r);
    assert(v->dragging && v->selected == GOOMBA);
    r.pressed = 0;
    r.released = DEPLOY;
    r.pointer.x = (640 + (14.5f - v->x) * pixels(v)) / 1280;
    r.pointer.y = (360 + (v->y - 2.5f) * pixels(v)) / 720;
    local(&g, &r);
    assert(actor(&g, 0) && actor(&g, 0)->kind == GOOMBA && g.player[0].coins == 4);
    assert(deploy(&g, &r, 0, CLOUD, (Point){24, 2}) == BUSY);
    r.pressed = LEAVE;
    r.released = 0;
    local(&g, &r);
    compact(&g);
    assert(overview(&g) && g.player[0].coins == 4);
    assert(!deploy(&g, &r, 0, SHORT_BAR, (Point){15, 2}));
    assert(g.actors[1].active == 60 && overview(&g));
    assert(deploy(&g, &r, 0, SHORT_BAR, (Point){15, 2}) == OCCUPIED);
    r.pressed = DEPLOY;
    r.pointer.x = .75f;
    r.pointer.y = .89f;
    local(&g, &r);
    assert(v->pan > 150 && v->map);
    r.pressed = 0;
    r.released = DEPLOY;
    g.tick = 299;
    step(&g, &r);
    assert(g.player[0].coins == 4);
    for (int k = 0; k < ACTORS - 2; k++) {
        assert(add(&g, GOOMBA, 0, (Point){12, 2}));
    }
    assert(!add(&g, SPINY, 0, (Point){12, 2}));
    assert(allowed(&g, 0, GOOMBA, (Point){14.5f, 2}) == FULL);
}
static void combat(void) {
    Siege g = duel(0, BLUE);
    LcRound r = {.count = 2, .winner = -1};
    Actor *a = actor(&g, 1);
    g.tick = 120;
    for (int i = 0; i < 2; i++) {
        Actor *b = add(&g, i ? BULLET : GOOMBA, 0, (Point){12.5f, 2});
        a->p = (Point){12.5f, 2 + body(b).y - .1f};
        a->v.y = -1;
        contacts(&g, &r);
        assert(b->dead && a->v.y == 9 && !a->dead);
    }
    assert(g.player[1].kills == 1);
    a->p = (Point){12.5f, 2};
    add(&g, FLOWER, -1, a->p);
    contacts(&g, &r);
    assert(a->power == 2);
    for (int i = 0; i < 3; i++) {
        hero_step(&g, &r, a, (Input){.action = true});
        g.tick += 14;
    }
    assert(owned(&g, 1, FIRE, FIRE) == 2);
    for (int j = 0; j < g.count; j++) {
        if (g.actors[j].kind == FIRE) {
            remove_actor(&g, g.actors + j);
        }
    }
    Actor *spiny = add(&g, SPINY, 0, a->p);
    contacts(&g, &r);
    assert(!a->power && !a->dead && !spiny->dead);
    g.tick += 90;
    contacts(&g, &r);
    assert(a->dead && g.player[0].coins == 10 && g.player[1].respawn == g.tick + 72);
    compact(&g);
    assert(!actor(&g, 1));
    respawn(&g, 1);
    a = actor(&g, 1);
    add(&g, STAR, -1, a->p);
    contacts(&g, &r);
    assert(a->star == g.tick + 480);
    Actor *boss = add(&g, BOSS, 0, a->p);
    contacts(&g, &r);
    assert(boss->dead);
    Actor *egg = add(&g, EGG, 0, (Point){8, 2});
    projectile(&g, egg);
    assert(egg->dead && owned(&g, 0, SPINY, SPINY) == 2);
    g.tiles[5][12] = HIDDEN;
    bump(&g, &r, a, 12, 5);
    assert(tile(&g, 12, 5) == USED && owned(&g, -1, STAR, STAR) == 1);
}
static void courses(void) {
    static LcScene scene;
    for (int stage = 0; stage < 2; stage++) {
        for (int kind = RED; kind <= BLUE; kind++) {
            Siege g = duel(stage, kind);
            LcRound r = {.count = 2, .winner = -1};
            draw(&g, &r, &scene);
            assert(scene.spriteLayer && scene.sprites.count > 200 && scene.sprites.count < 1472);
            memset(&scene, 0, sizeof scene);
            for (int tick = 0; tick < 2600 && r.winner == -1; tick++) {
                step(&g, &r);
            }
            assert(g.team == 1 && lc_winners(&r) == 2);
        }
    }
    LcRound r = {.count = 12, .seed = 321, .winner = -1};
    Siege g;
    initialize(&g, &r, NULL);
    for (int t = 0; t < 280; t++) {
        step(&g, &r);
    }
    Siege copy = g;
    LcRound saved = r;
    for (int t = 0; t < 120; t++) {
        step(&g, &r);
        step(&copy, &saved);
    }
    assert(!memcmp(&g, &copy, sizeof g));
    g.tick = LIMIT - 1;
    for (int t = 0; t < 151; t++) {
        step(&g, &r);
    }
    assert(g.team == 2 && r.winner >= 0);
    for (int i = 0; i < 12; i++) {
        assert(!!(lc_winners(&r) & (1u << i)) == (g.player[i].hero < 0));
    }
}

int main(void) {
    placement();
    combat();
    courses();
    return 0;
}
