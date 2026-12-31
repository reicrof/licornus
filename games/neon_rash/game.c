#include <licornus/game.h>
#include "arena.h"
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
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
    unsigned seat = r->routedInputs ? r->localPlayer : 0;
    LcInput local = lc_player_input(r, seat);
    if (!r->routedInputs) {
        local.yaw = r->pointer.dx * .005f;
        local.pitch = -r->pointer.dy * .005f;
    }
    Rider *watch = a->riders + a->watch;
    float old = watch->heading;
    if (a->riders->hp >= 3) {
        a->orbit = lc_wrap_angle(a->orbit - local.yaw);
        a->pitch = lc_clamp(a->pitch + local.pitch, -1.117f, 1.047f);
    }
    for (unsigned i = 0; i < r->count; i++) {
        Rider *p = a->riders + i;
        if (p->hp >= 3) {
            continue;
        }
        Input input = lc_player_bot(r, i) ? bot(a, r, i) : i == seat ? local : lc_player_input(r, i);
        move(a, p, i, r, input);
        if (p->hp < 3) {
            equipment(p, input, r);
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        projectile(a, r, i);
    }
    contacts(a, r);
    if (a->watch) {
        a->orbit = lc_wrap_angle(a->orbit + old - watch->heading);
    }
    a->transition = fmaxf(0, a->transition - r->dt);
    unsigned alive = 0, last = 0;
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
                float yaw = watch->heading + (a->watch ? a->orbit : watch->aim);
                a->oldForward = lc_aim(LC_PI - yaw, a->watch ? a->pitch : watch->pitch);
                a->oldEye = lc_vsub(lc_xyz(watch->pos, watch->height + 1.35f), lc_vmul(a->oldForward, 6));
                a->transition = .55f;
                a->orbit = a->pitch = 0;
                a->watch = id;
                break;
            }
        }
    }
    if (r->practice) {
        if (a->riders->hp >= 3 || (r->count > 1 && alive < 2)) {
            memset(a, 0, sizeof *a);
            initialize(a, r, NULL);
        }
        return;
    }
    if (alive <= 1) {
        for (unsigned i = 0; i < r->count; i++) {
            const Rider *p = a->riders + i;
            float t = p->hp < 3 ? r->time + r->dt : p->rideEnd;
            int place = 1;
            for (unsigned j = 0; j < r->count; j++) {
                const Rider *q = a->riders + j;
                place += (q->hp < 3 ? r->time + r->dt : q->rideEnd) > t;
            }
            lc_place(r, i, place);
            lc_stat(r, i, 0, "Survival", "%.2f s", fminf(t, r->time));
            lc_stat(r, i, 1, "Wrecks", "%u", p->kills);
            lc_stat(r, i, 2, "Blocks", "%u", p->blocks);
        }
        if (alive) {
            if (!a->riders[last].hp) {
                lc_badge(r, last);
            }
            lc_highlight(r, last, "Last rider standing", a->riders[last].hp == 2 ? 95 : 70);
            lc_win(r, last);
        } else {
            lc_highlight(r, 0, "Mutual destruction", 78);
            lc_win(r, -2);
        }
    }
}
static void bike(LcScene *s, const LcRound *r, unsigned id, V pos, float y, float heading, float thrown,
                 float charge) {
    unsigned first = s->props;
    uint32_t finishes[] = {id || !r->metal[0] ? 0x2e3540 : r->metal[0],
                           id || !r->metal[1] ? 0x2e3540 : r->metal[1], lc_ion_glow(r->color[id], 1.35f),
                           0x151827, id || !r->metal[0] ? 0x2e3540 : r->metal[0]};
    for (int i = 0; i < 5; i++) {
        char name[16];
        snprintf(name, sizeof name, "bike%d", i);
        if (lc_prop(s, name, pos.x, y, pos.z, heading, 1, finishes[i]) && i == 2) {
            lc_prop_gain(s, 8.5f);
        }
    }
    // Coil while charging, then continue from that pose into release and
    // recovery.
    bool throwing = thrown > 0 || charge > 0;
    float pose = thrown > 0 ? .6f - thrown * (.48f / .36f) : .12f * lc_clamp(charge / .04f, 0, 1);
    lc_actor(s, id, pos.x, y, pos.z, heading, throwing ? "throw" : "ride", throwing ? pose : r->time);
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
#include "view.h"
LC_GAME(.initialize = initialize, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION, .timing = timing, .draw = intro}, .id = "neon_rash",
        .state_size = sizeof(Arena), .step = step, .draw = draw, .preview = preview,
        .badge = "Pristine Finish", .description = "Survive the arena without taking a hit.")
