#include <licornus/game.h>
typedef struct {
    int charges, taps;
    float next, press, think;
} Player;
typedef struct {
    int target, hits, last;
    float interval;
    Player player[LC_PLAYERS];
} Counter;
static void step(void *data, LcRound *r) {
    Counter *c = data;
    if (!r->tick) {
        c->target = 5 * r->count + lc_rand(r, 10 * r->count + 1);
        c->interval = 15 / fmaxf(1, ceilf((float)c->target / r->count) - 3);
        for (unsigned i = 0; i < r->count; i++) {
            c->player[i] = (Player){5, 0, 0, -1, .55f + .001f * lc_rand(r, 1200)};
        }
    }
    unsigned start = lc_rand(r, r->count);
    for (unsigned j = 0; j < r->count; j++) {
        unsigned i = (start + j) % r->count;
        Player *p = &c->player[i];
        if (p->charges < 5 && r->time >= p->next) {
            p->charges++;
            p->next += c->interval;
        }
        bool tap = i ? r->time >= p->think : (r->pressed & ACTION) != 0;
        if (!tap) {
            continue;
        }
        p->think = r->time + .22f + lc_rand(r, 1100) * .001f;
        if (!p->charges || r->time - p->press < .075f) {
            continue;
        }
        if (p->charges-- == 5) {
            p->next = r->time + c->interval;
        }
        p->press = r->time;
        p->taps++;
        c->last = (int)i;
        lc_sound(r, "tap");
        if (++c->hits == c->target) {
            if (p->taps == 1) {
                lc_badge(r, i);
            }
            lc_highlight(r, i, p->taps == 1 ? "One-tap wonder" : "The winning tap",
                         p->taps == 1 ? 100 : 65);
            lc_win(r, i);
            return;
        }
    }
    if (r->time >= 45) {
        lc_win(r, c->hits ? c->last : -2);
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Counter *c = data;
    float radius = fmaxf(1.1f, r->count * .21f);
    lc_camera(s, 0, 2.65f + radius, 3.9f + radius, 0, -.49f, .85f);
    lc_box(s, 0, -.22f, 0, 22, .4f, 20, 0x253159);
    // Concentric light strips mark the edge of the stage.
    for (int k = 0; k < 48; k++) {
        float a = LC_PI * k / 24, b = LC_PI * (k + 1) / 24;
        float edge = radius + 1.15f;
        lc_beam(s, edge * sinf(a), edge * cosf(a), edge * sinf(b), edge * cosf(b), .008f, .055f, .032f,
                k % 4 ? 0x5084bb : 0x60d3cb);
        if (k % 2) {
            continue;
        }
        float h = 1.1f + .52f * cosf(a * 4 + r->time * 1.2f);
        lc_box(s, 6 * sinf(a), h / 2, 6 * cosf(a), .24f, h, .24f, 0x554787);
        lc_box(s, 6 * sinf(a), h, 6 * cosf(a), .3f, .085f, .3f, k % 4 ? 0xffbc5c : 0x61ffe0);
    }
    float size = fmaxf(1.15f, 1.39f * (radius - .30f));
    lc_box(s, 0, .43f, 0, size, .85f, size, 0x17243e);
    lc_box(s, 0, .88f, 0, size + .03f, .07f, size + .03f, 0xffcc5c);
    float age = 1;
    for (unsigned i = 0; i < r->count; i++) {
        float a = 2 * LC_PI * i / r->count - 1.57f, x = radius * sinf(a), z = radius * cosf(a),
              dt = r->time - c->player[i].press;
        age = fminf(dt, age);
        lc_actor(s, i, x, 0, z, a + LC_PI, dt < .23f ? "button_press" : "idle",
                 dt < .23f ? fminf(.227f, dt + .057f) : r->time);
        if (dt < .23f) {
            lc_face(s, i, "focused");
        }
        lc_box(s, x, .01f, z, .68f, .04f, .68f, r->color[i]);
    }
    lc_box(s, 0, age < .13f ? .91f : 1.01f, 0, size - .22f, .19f, size - .22f, 0xf24a54);
    lc_heading(s, "%d   /   %d", c->hits, c->target);
    lc_detail(s, "Your charges   %d / 5      +1 every %.1fs", c->player[0].charges, c->interval);
    lc_meter(s, c->player[0].charges * .2f);
}
LC_GAME(.id = "quick_tap", .state_size = sizeof(Counter), .step = step, .draw = draw,
        .badge = "One-Tap Wonder", .description = "Win with your only accepted tap.")
