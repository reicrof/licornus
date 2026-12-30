#include <licornus/game.h>
#include "arena.h"
static void step(void *data, LcRound *r) {
    Arena *a = data;
    if (!r->tick) {
        for (unsigned i = 0; i < r->count; i++) {
            float angle = 2 * LC_PI * i / r->count;
            Rider *p = &a->riders[i];
            p->pos = mul(forward(angle), 89);
            p->heading = angle + LC_PI;
            p->energy = p->battery = 1;
            p->lastHit = -1;
            p->lastPos = p->pos;
            p->ram = -1;
            p->disc.ignore = -1;
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        Rider *p = a->riders + i;
        if (p->hp >= 3) {
            continue;
        }
        Input input = i ? bot(a, r, i) : (Input){r->held, r->pressed, r->aimX, r->aimY};
        move(a, p, i, r, input);
        equipment(p, input, r);
    }
    r->aimX = r->aimY = 0;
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
            if (q->hp >= 3 || fabsf(p->height - q->height) > 1 || dist(p->pos, q->pos) > .95f) {
                continue;
            }
            V normal = direction(sub(p->pos, q->pos));
            if (dot(normal, normal) < .5f) {
                normal = (V){1, 0};
            }
            p->pos = add(p->pos, mul(normal, .55f));
            q->pos = add(q->pos, mul(normal, -.55f));
            if (dot(forward(p->heading), forward(q->heading)) < .45f) {
                hit(p, r, i, 1);
                hit(q, r, j, 1);
            }
            p->heading = bearing(normal);
            q->heading = bearing(mul(normal, -1));
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        if (a->riders[i].hp < 3) {
            alive++;
            last = i;
        }
    }
    if (a->riders[a->watch].hp >= 3 || ((r->pressed & ACTION) && a->riders[0].hp >= 3)) {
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
    uint32_t finishes[] = {id ? 0x20233f : r->metal[1], id ? 0x7f8ca9 : r->metal[0], r->color[id], 0x141624,
                           0xe0faff};
    for (int i = 0; i < 5; i++) {
        char name[8];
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
        V rear = add(pos, mul(forward(heading), -1.32f));
        s->logoAt = (LcVec){rear.x, y + .72f, rear.z};
        s->logoSize = .35f;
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
    V from = add(p->pos, mul(forward(angle), -6.2f));
    lc_camera(s, from.x, p->height + 3.1f, from.z, LC_PI - angle, -.23f + p->pitch * .56f, 1.03f);
    s->night = true;
    s->reticle = !a->watch;
    lc_box(s, 0, -.16f, 0, 210, .3f, 210, 0x091027);
    for (int k = -9; k <= 9; k++) {
        lc_box(s, k * 10, .001f, 0, .095f, .015f, 192, 0x24517e);
        lc_box(s, 0, .001f, k * 10, 192, .015f, .095f, 0x24517e);
    }
    for (int k = 0; k < 64; k++) {
        V x = mul(forward(k * LC_PI / 32), 96), y = mul(forward((k + 1) * LC_PI / 32), 96);
        lc_beam(s, x.x, x.z, y.x, y.z, .68f, .23f, 1.36f, k % 4 ? 0x642baf : 0x1ba7fc);
    }
    for (int j = 0; j < RAMPS; j++) {
        V start = ramp(j), axis = forward(ramp_angle(j)), center = add(start, mul(axis, 3.5f));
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
                for (int j = 0; j < 12; j++) {
                    V u = add(q->pos, mul(forward(j * LC_PI / 6), 1.75f)),
                      v = add(q->pos, mul(forward((j + 1) * LC_PI / 6), 1.75f));
                    lc_beam(s, u.x, u.z, v.x, v.z, q->height + .48f, .065f, .08f, 0x49fff5);
                    lc_beam(s, u.x, u.z, v.x, v.z, q->height + 1.5f, .035f, .04f, 0x49fff5);
                }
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
                float d = dist(w->b, p->pos);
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
LC_GAME(.id = "neon_rash", .state_size = sizeof(Arena), .step = step, .draw = draw, .preview = preview,
        .mouse_aim = true, .badge = "Pristine Finish",
        .description = "Survive the arena without taking a hit.")
