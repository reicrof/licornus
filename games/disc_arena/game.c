#include <licornus/game.h>
#include "court.h"
#include "players.h"
#include "flight.h"
#include "pulse.h"

static unsigned finalists(Arena *a, LcRound *r) {
    r->pointScale = 2;
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = a->runner + i;
        lc_points(r, i, p->halves);
        if (p->blocks >= 3 || p->bestCombo >= 3 || p->kills >= 5) {
            lc_badge(r, i);
        }
    }
    a->leaders = lc_leaders(r, (1u << r->count) - 1);
    unsigned n = 0;
    for (unsigned i = 0; i < r->count; i++) {
        if (a->leaders & (1u << i)) {
            n++;
            lc_highlight(r, i, "Disc Arena champion", 55);
        }
    }
    return n;
}
static void step(void *data, LcRound *r) {
    Arena *a = data;
    if (a->finale) {
        if (!--a->finale) {
            lc_share_win(r, a->leaders);
        }
        return;
    }
    if (a->last) {
        a->last--;
    }
    unsigned frame = (r->tick % ROUND) * PULSE_RATE / 60;
    float target = pulse[frame] / 255.f;
    a->bass += (target - a->bass) * (1 - expf(-r->dt / (target > a->bass ? .06f : .22f)));
    Intent cmd[LC_PLAYERS] = {0};
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = a->runner + i;
        if (p->dead) {
            if (!--p->dead) {
                respawn(a, i, r);
            } else {
                continue;
            }
        }
        Intent in = cmd[i] = i ? bot(a, r, i) : human(p, r);
        p->yaw = in.yaw;
        p->pitch = in.pitch;
        equipment(p, in, r, i);
        if (!i || !r->practice) {
            acrobatics(p, in, r->dt);
        }
    }
    separate(a, r->count);
    for (unsigned i = 0; i < r->count; i++) {
        travel_disc(a, r, i, cmd[i]);
    }
    clashes(a, r);
    if (!a->runner->dead) {
        a->watch = 0;
    } else if (a->runner[a->watch].dead || (r->pressed & NEXT)) {
        for (unsigned j = 1; j <= r->count; j++) {
            unsigned k = (a->watch + j) % r->count;
            if (!a->runner[k].dead) {
                a->watch = k;
                break;
            }
        }
    }
    if (!r->practice && r->tick + 1 >= ROUND) {
        unsigned n = finalists(a, r);
        a->finale = 360 + 120 * ((int)n - 1);
    }
}
#include "view.h"
LC_GAME(.id = "disc_arena", .mouse_aim = true, .state_size = sizeof(Arena), .initialize = initialize,
        .step = step, .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .bindings = bindings,
        .cinematic = {.policy = LC_FIRST_PER_SESSION, .timing = intro_timing, .draw = intro_draw},
        .badge = "Disc ace",
        .description = "Make five kills, three consecutive kills or three deflections.")
