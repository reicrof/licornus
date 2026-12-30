#include <licornus/game.h>
#include "garden.h"
#include "workers.h"

static void bindings(const LcPregameContext *context, LcBindings *b) {
    (void)context;
    lc_bind_movement(b);
    lc_bind(b, "touch", ACTION, 'E', 0);
}
static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Garden *g = state;
    *g = (Garden){.n = r->count, .pitch = 38 * deg, .zoom = 15};
    if (!lc_teams(&g->teams, r, 2)) {
        g->n = 0;
        return;
    }
    // A heavy load must be deliverable by the smaller team's workers.
    g->capacity = (int)lc_clamp(fminf(g->teams.size[0], g->teams.size[1]) - 1, 1, 3);
    for (int i = 0; i < g->n; i++) {
        int t = g->teams.side[i], j = g->teams.slot[i];
        V pos = {-3.6f + j * .8f, (t ? 1 : -1) * 11.3f * scale};
        g->p[i] = (Player){.pos = pos,
                           .visual = pos,
                           .team = t,
                           .king = !j,
                           .load = -1,
                           .touch = -1,
                           .goal = -1,
                           .avoid = -1,
                           .yaw = t ? LC_PI : 0,
                           .height = j ? .25f : 0};
        if (!j) {
            g->king[t] = i;
        }
        lc_points(r, i, 0);
    }
    g->yaw = g->p->team ? 0 : LC_PI;
    g->focus = lc_xyz(g->p->pos, g->p->height + 1);
    for (int k = 0; k < COUNT; k++) {
        int tier = k == 30 ? 3 : k % 15 / 5;
        float sign = k < 15 ? scale : -scale;
        V pos = {(k % 5 - 2) * sign * ((float[]){7, 3, 2.7f, 0})[tier],
                 -sign * ((float[]){9, 6.5f, 1.8f, 0})[tier]};
        g->item[k] = (Prize){.pos = pos, .visual = pos, .tier = tier, .converter = -1, .owner = -1};
    }
}
static void finish(Garden *g, LcRound *r) {
    int first = g->score[0] == g->score[1] ? -1 : g->score[0] < g->score[1];
    for (int i = 0; i < g->n; i++) {
        Player *p = g->p + i;
        lc_place(r, i, first < 0 || p->team == first ? 1 : 2);
        lc_stat(r, i, 0, "Team", "%s", p->team ? "South" : "North");
        lc_stat(r, i, 1, "Points", "%d", g->score[p->team]);
        lc_stat(r, i, 2, "Gilded", "%d", p->converted);
        lc_stat(r, i, 3, "Carried", "%d", p->returned);
    }
    if (!g->deliveries) {
        lc_highlight(r, 0, "Final moments", 1);
    }
    lc_share_win(r, first < 0 ? 0 : g->teams.members[first]);
}
static void follow(Garden *g, float dt) {
    float blend = 1 - expf(-18 * dt);
    for (int i = 0; i < g->n; i++) {
        Player *p = g->p + i;
        V move = lc_sub(p->pos, p->visual);
        p->visual = lc_add(p->visual, lc_mul(move, blend));
        if (!p->king) {
            p->height += blend * (.25f + .06f * sinf(4 * g->tick * dt + i) - p->height);
        }
        if (p->load >= 0) {
            move = lc_sub(g->item[p->load].pos, p->visual);
        }
        if (p->touch >= 0) {
            move = lc_sub(g->item[p->touch].pos, p->visual);
        }
        if (lc_length(move) > .05f) {
            p->yaw += lc_wrap_angle(lc_bearing(move) - p->yaw) * (1 - expf(-14 * dt));
        }
        p->phase += dt;
    }
    for (int k = 0; k < COUNT; k++) {
        Prize *o = g->item + k;
        o->visual = lc_add(o->visual, lc_mul(lc_sub(o->pos, o->visual), blend));
        o->lift += blend * ((o->n ? .28f : 0) - o->lift);
    }
    g->focus = lc_vlerp(g->focus, lc_xyz(g->p->visual, g->p->height + 1), 1 - expf(-16 * dt));
}
static void step(void *state, LcRound *r) {
    Garden *g = state;
    if (!g->n) {
        lc_win(r, -2);
        return;
    }
    g->yaw = lc_wrap_angle(g->yaw + .3f * deg * r->pointer.dx);
    g->pitch = lc_clamp(g->pitch + .2f * deg * r->pointer.dy, 5 * deg, 65 * deg);
    g->zoom = lc_clamp(g->zoom - 1.5f * r->pointer.wheel, 9, 24);
    V v = {!!(r->held & RIGHT) - !!(r->held & LEFT), !!(r->held & GUARD) - !!(r->held & BOOST)};
    g->p->input = lc_rotate(lc_limit(v, 1), -g->yaw);
    interact(g, r, 0, (g->p->king ? r->held : r->pressed) & ACTION);
    for (int i = 1; i < g->n; i++) {
        bot(g, r, i);
    }
    for (int i = 0; i < g->n; i++) {
        walk(g->p + i, r->dt);
    }
    for (int k = 0; k < COUNT; k++) {
        if (g->item[k].n) {
            carry(g, g->item + k, r->dt);
        }
    }
    convert(g, r);
    for (int k = 0; k < COUNT; k++) {
        deliver(g, r, g->item + k);
    }
    follow(g, r->dt);
    if (++g->tick >= LIMIT) {
        finish(g, r);
    }
}
#include "view.h"
LC_GAME(.id = "midas_touch", .state_size = sizeof(Garden), .initialize = initialize, .step = step,
        .draw = draw, .bindings = bindings, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Gold rush",
        .description = "Convert or help deliver three treasures in a single round.")
