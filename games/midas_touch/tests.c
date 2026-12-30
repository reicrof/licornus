#include <assert.h>
#define LC_ENTRY midas_rules
#include "game.c"

static Garden g;
static LcRound r;
static LcScene scene;
static void setup(int count, unsigned seed) {
    r = (LcRound){.count = count, .seed = seed, .dt = 1.f / 60, .winner = -1};
    initialize(&g, &r, NULL);
}
static void advance(void) {
    r.sources = 0;
    r.sound[0] = 0;
    step(&g, &r);
    r.tick++;
    r.time += r.dt;
    r.pressed = 0;
}
static void map(void) {
    for (int n = 6; n <= 12; n++) {
        setup(n, 629);
        for (int i = 0; i < n; i++) {
            Player *p = g.p + i;
            assert(home(p->pos, p->team));
            assert(p->king == (g.king[p->team] == i));
            assert(g.teams.members[p->team] & (1u << i));
        }
        assert((int)g.teams.size[0] == (n + 1) / 2 && (int)g.teams.size[1] == n / 2);
        int total = 0;
        for (int k = 0; k < 31; k++) {
            Prize *o = g.item + k;
            assert(required(&g, o) <= n / 2 - 1);
            assert(o->tier == (k == 30 ? 3 : k % 15 / 5));
            if (k < 15) {
                assert(lc_length(lc_add(o->pos, g.item[k + 15].pos)) < .001f);
            }
            total += value(o);
        }
        assert(total == 110 && g.item[30].pos.x == 0 && g.item[30].pos.z == 0);
        V start = g.p->pos;
        r.held = BOOST;
        advance();
        assert(fabsf(g.p->pos.z) < fabsf(start.z));
        r.pointer = (LcPointer){.wheel = 20, .dy = 400};
        advance();
        assert(g.zoom == 9 && fabsf(g.pitch - 65 * deg) < .0001f);
    }
    assert(footing((V){-22, -15}) == .55f && footing((V){22, 15}) == .55f);
    assert(footing((V){-22, 3}) == .3f && footing((V){22, -3}) == .3f);
    Player king = {.king = true, .load = -1, .pos = {15, -13}, .input = {0, 1}};
    Player worker = king;
    worker.king = false;
    for (int i = 0; i < 80; i++) {
        walk(&king, r.dt);
        walk(&worker, r.dt);
    }
    assert(king.pos.z < -12.7f && worker.pos.z > -5);
    king.pos.x = 0;
    for (int i = 0; i < 80; i++) {
        walk(&king, r.dt);
    }
    assert(king.pos.z > -7);
}
static void channel(void) {
    for (int tier = 0; tier <= 3; tier++) {
        setup(6, 875);
        int id = tier == 3 ? 30 : tier * 5;
        Prize *o = g.item + id;
        for (int t = 0; t < 2; t++) {
            int king = g.king[t];
            g.p[king].pos = o->pos;
            interact(&g, &r, king, true);
            assert(g.p[king].touch == id);
        }
        convert(&g, &r);
        assert(o->ticks == 1 && o->active);
        interact(&g, &r, g.king[0], false);
        g.p[g.king[1]].pos = base(1);
        convert(&g, &r);
        assert(o->ticks == 1 && !o->active);
        interact(&g, &r, g.king[0], true);
        int target = tier == 0 ? 180 : tier == 1 ? 240 : 300;
        for (int t = 1; t < target - 1; t++) {
            convert(&g, &r);
        }
        assert(!gold(o) && o->ticks == target - 1);
        o->pos = g.p[g.king[0]].pos = base(0);
        convert(&g, &r);
        assert(gold(o) && !o->active && r.sources == 1);
        deliver(&g, &r, o);
        deliver(&g, &r, o);
        assert(g.score[0] == value(o) && g.deliveries == 1 && !strcmp(r.sound, "score"));
    }
}
static void tug(void) {
    setup(8, 93);
    Prize *o = g.item + 30;
    int hands[2][3] = {0};
    for (int i = 0; i < 8; i++) {
        Player *p = g.p + i;
        if (p->king) {
            continue;
        }
        hands[p->team][g.teams.slot[i] - 1] = i;
        p->pos = o->pos;
        p->input = (V){0, p->team ? 1 : -1};
    }
    interact(&g, &r, hands[0][0], true);
    assert(rate(&g, o) == .01f);
    interact(&g, &r, hands[1][0], true);
    carry(&g, o, r.dt);
    assert(o->owner == -1 && o->pos.z == 0);
    o->pos = base(0);
    o->ticks = duration(o);
    deliver(&g, &r, o);
    assert(!o->delivered);
    o->pos = (V){0};
    interact(&g, &r, hands[1][1], true);
    assert(fabsf(rate(&g, o) - .005f) < .0001f);
    interact(&g, &r, hands[1][2], true);
    assert(fabsf(rate(&g, o) - 2.f / 3) < .0001f);
    carry(&g, o, r.dt);
    assert(fabsf(o->pos.z - .05f) < .0001f);
    o->pos = base(0);
    deliver(&g, &r, o);
    assert(!o->delivered);
    o->pos = base(1);
    deliver(&g, &r, o);
    assert(o->delivered && g.score[1] == 10);
    for (int i = 0; i < 8; i++) {
        assert(g.p[i].load < 0);
    }
    finish(&g, &r);
    assert(lc_winners(&r) == g.teams.members[1]);
    setup(6, 83);
    finish(&g, &r);
    assert(r.winner == -2 && !lc_winners(&r));
}
static void presentation(void) {
    setup(12, 118);
    for (int i = 0; i < 12; i++) {
        g.p[i].visual = g.p[i].pos = g.p->pos;
    }
    g.tick = 21;
    scene = (LcScene){0};
    draw(&g, &r, &scene);
    assert(scene.skyProp && scene.canvas.ink[scene.canvas.count - 1].alpha == 128);
    unsigned named = 0;
    LcLabels boxes = {0};
    for (unsigned j = 0; j < scene.canvas.count; j++) {
        const LcInk *a = scene.canvas.ink + j;
        if (a->kind == LC_INK_CENTER_NAME) {
            assert(lc_reserve_label(&boxes, a->x, a->y, a->w, 18));
            named |= 1u << a->offset;
        }
    }
    assert(named == 4095);
    Prize *o = g.item + 30;
    o->ticks = 150;
    scene = (LcScene){0};
    treasure(&scene, &g, 30, false);
    assert(scene.props == 2 && !strcmp(scene.prop[0].name, "relic") &&
           !strcmp(scene.prop[1].name, "r_gold") && scene.propWeights[1][0] == .5f);
    o->ticks = 300;
    scene = (LcScene){0};
    treasure(&scene, &g, 30, false);
    assert(scene.props == 1 && !strcmp(scene.prop[0].name, "r_gold"));
}
static void rounds(void) {
    for (int n = 6; n <= 12; n++) {
        setup(n, 452 + n);
        int tugs = 0;
        for (int j = 0; j < LIMIT; j++) {
            advance();
            if (!(j % 120)) {
                scene = (LcScene){0};
                draw(&g, &r, &scene);
                assert(scene.canvas.count < 256 && scene.props < 128 && scene.canvas.used < 2048);
            }
            if (j == 1680) {
                Garden fork = g;
                LcRound earlier = r;
                for (int q = 0; q < 90; q++) {
                    advance();
                    earlier.sources = 0;
                    earlier.sound[0] = 0;
                    step(&fork, &earlier);
                    earlier.tick++;
                    earlier.time += earlier.dt;
                }
                assert(!memcmp(&g, &fork, sizeof g));
                j += 90;
            }
            for (int k = 0; k < 31; k++) {
                Prize *o = g.item + k;
                tugs += o->count[0] && o->count[1];
                assert(o->n == o->count[0] + o->count[1]);
                for (int z = 0; z < o->n; z++) {
                    assert(g.p[o->carriers[z]].load == k);
                }
            }
        }
        printf("%d seats  %d - %d  %d deliveries  %d contested ticks  local %s %d\n", n, g.score[0],
               g.score[1], g.deliveries, tugs, g.p->king ? "king" : "worker", g.p->team);
        assert(r.winner != -1 && g.deliveries && r.pointMask == (1u << n) - 1);
    }
}
int main(void) {
    map();
    channel();
    tug();
    presentation();
    rounds();
    return 0;
}
