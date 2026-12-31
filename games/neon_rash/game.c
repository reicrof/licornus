#include <licornus/game.h>
#include "arena.h"
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    Arena *a = data;
    for (unsigned i = 0; i < r->count; i++) {
        float angle = 2 * LC_PI * i / r->count;
        Rider *p = &a->riders[i];
        p->pos = lc_mul(lc_forward(angle), 89);
        p->heading = angle + LC_PI;
        p->energy = p->battery = 1;
        p->lastHit = -1;
        p->lastPos = p->pos;
        p->ram = -1;
        p->disc.ignore = -1;
    }
}
static void step(void *data, LcRound *r) {
    Arena *a = data;
    LcInput local = lc_player_input(r, r->routedInputs ? r->localPlayer : 0);
    for (unsigned i = 0; i < r->count; i++) {
        Rider *p = a->riders + i;
        if (p->hp >= 3) {
            continue;
        }
        Input input = lc_player_bot(r, i) ? bot(a, r, i) : lc_player_input(r, i);
        move(a, p, i, r, input);
        equipment(p, input, r);
    }
    for (unsigned i = 0; i < r->count; i++) {
        projectile(a, r, i);
    }
    unsigned alive = 0, last = 0;
    for (unsigned i = 0; i < r->count; i++) {
        Rider *p = a->riders + i;
        if (p->hp >= 3) {
            continue;
        }
        for (unsigned j = i + 1; j < r->count; j++) {
            Rider *q = a->riders + j;
            if (q->hp >= 3 || fabsf(p->height - q->height) > 1 || lc_dist(p->pos, q->pos) > .95f) {
                continue;
            }
            V normal = lc_direction(lc_sub(p->pos, q->pos));
            if (lc_dot(normal, normal) < .5f) {
                normal = (V){1, 0};
            }
            p->pos = lc_add(p->pos, lc_mul(normal, .55f));
            q->pos = lc_add(q->pos, lc_mul(normal, -.55f));
            if (lc_dot(lc_forward(p->heading), lc_forward(q->heading)) < .45f) {
                hit(p, r, i, 1);
                hit(q, r, j, 1);
            }
            p->heading = lc_bearing(normal);
            q->heading = lc_bearing(lc_mul(normal, -1));
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        if (a->riders[i].hp < 3) {
            alive++;
            last = i;
        }
    }
    if (a->riders[a->watch].hp >= 3 || ((local.pressed & ACTION) && a->riders[0].hp >= 3)) {
        for (unsigned i = 1; i <= r->count; i++) {
            int id = (a->watch + i) % r->count;
            if (a->riders[id].hp < 3) {
                a->watch = id;
                break;
            }
        }
    }
    if (alive <= 1) {
        if (alive) {
            if (!a->riders[last].hp) {
                lc_badge(r, last);
            }
            lc_highlight(r, last, "Last rider standing", a->riders[last].hp == 2 ? 95 : 70);
            lc_win(r, last);
        } else {
            lc_win(r, -2);
        }
    }
}
static void bike(LcScene *s, const LcRound *r, unsigned id, V pos, float y, float heading, float thrown,
                 float charge) {
    unsigned first = s->props;
    uint32_t finishes[] = {id ? 0x20233f : r->metal[1], id ? 0x7f8ca9 : r->metal[0], r->color[id], 0x141624,
                           0xe0faff};
    for (int i = 0; i < 5; i++) {
        char name[16];
        snprintf(name, sizeof name, "bike%d", i);
        lc_prop(s, name, pos.x, y, pos.z, heading, 1, finishes[i]);
    }
    // Coil while charging, then continue from that pose into release and
    // recovery.
    bool throwing = thrown > 0 || charge > 0;
    float pose = thrown > 0 ? .6f - thrown * (.48f / .36f) : .12f * lc_clamp(charge / .04f, 0, 1);
    lc_actor(s, id, pos.x, y - .045f, pos.z, heading, throwing ? "throw" : "ride",
             throwing ? pose : r->time);
    if (throwing) {
        lc_face(s, id, "focused");
    }
    if (!id) {
        lc_prop_logo(s, first, (LcVec){0, .72f, -1.23f}, .35f, .42f);
    }
}
static void preview(const LcRound *r, LcScene *s) {
    float yaw = s->actor[0].yaw;
    lc_camera(s, -1.43f, 1.6f, 5.1f, 0, -.14f, .72f);
    bike(s, r, 0, (V){0, 0}, 0, yaw + .95f, 0, 0);
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Arena *a = data;
    const Rider *p = &a->riders[a->watch];
    float angle = p->heading + p->aim;
    V from = lc_add(p->pos, lc_mul(lc_forward(angle), -6.2f));
    lc_camera(s, from.x, p->height + 3.1f, from.z, LC_PI - angle, -.23f + p->pitch * .56f, 1.03f);
    s->night = true;
    if (!a->watch) {
        lc_reticle(s, .5f, 232.f / 720);
    }
    lc_box(s, 0, -.16f, 0, 210, .3f, 210, 0x091027);
    lc_grid(s, 192, 10, .095f, .015f, 0x24517e, 0x24517e);
    lc_band(s, (LcVec){0, .68f, 0}, 96, .23f, 1.36f, 0x642baf, 64, 4, 0x1ba7fc);
    for (int j = 0; j < RAMPS; j++) {
        V start = ramp(j), axis = lc_forward(ramp_angle(j)), center = lc_add(start, lc_mul(axis, 3.5f));
        LcBox *b = lc_box(s, center.x, 1.60f, center.z, 4.8f, .21f, 7.76f, 0xff4187);
        if (b) {
            b->yaw = ramp_angle(j);
            b->tilt = -atanf(.48f);
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        const Rider *q = a->riders + i;
        if (q->hp < 3) {
            bike(s, r, i, q->pos, q->height, q->heading, q->thrown, q->charge);
            if (q->guard) {
                LcVec center = {q->pos.x, q->height + .48f, q->pos.z};
                lc_band(s, center, 1.75f, .065f, .08f, 0x49fff5, 12, 0, 0);
                center.y = q->height + 1.5f;
                lc_band(s, center, 1.75f, .035f, .04f, 0x49fff5, 12, 0, 0);
            }
        }
        const Disc *d = &q->disc;
        if (d->active) {
            lc_prop(s, "disc0", d->pos.x, d->height, d->pos.z, r->time * 7, 1, 0xeeefff);
            lc_prop(s, "disc1", d->pos.x, d->height, d->pos.z, r->time * 7, 1, r->color[i]);
        }
        if (q->hitFlash > 0) {
            lc_box(s, q->pos.x, q->height + 1.6f, q->pos.z, .54f, .54f, .54f, 0xff5451);
        }
    }
    if (a->blast > 0) {
        lc_box(s, a->center.x, 1, a->center.z, 3, 3, 3, 0xffb653);
    }
    for (int pass = 0; pass < 2; pass++) {
        for (unsigned i = 0; i < r->count; i++) {
            const Rider *q = &a->riders[i];
            for (int j = q->head - 1; j >= q->tail && s->boxes < LC_BOXES; j--) {
                const Wall *w = q->wall + j % SEGMENTS;
                float d = lc_dist(w->b, p->pos);
                if ((pass == 0) != (d < 29) || d > 105) {
                    continue;
                }
                lc_beam(s, w->a.x, w->a.z, w->b.x, w->b.z, w->y + .675f, .075f, 1.35f, r->color[i]);
            }
        }
    }
    lc_heading(s, "%s    %d / 3    %s", a->watch ? "SPECTATING" : "ARMOR", 3 - p->hp,
               r->time >= 90 ? "OVERTIME" : "");
    lc_detail(s, "Energy %.0f%%   Shield %.0f%%   %s   %.0fs", 100 * p->energy, 100 * p->battery,
              p->respawn > 0   ? "REBUILDING"
              : p->disc.active ? "DISC OUT"
              : p->charge > 0  ? "CHARGING"
                               : "READY",
              r->time);
    lc_meter(s, p->charge > 0 ? p->charge : p->energy);
}
LC_GAME(.initialize = initialize, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_NO_CINEMATIC}, .id = "neon_rash", .state_size = sizeof(Arena),
        .step = step, .draw = draw, .preview = preview, .badge = "Pristine Finish",
        .description = "Survive the arena without taking a hit.")
