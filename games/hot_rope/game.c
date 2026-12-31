#include <licornus/game.h>

enum { MAX_JUMPERS = 10 };
static const double air = .55, apex = 1.2, start = 2.4, fastest = .72, ramp = 45;
static const double pivot = 2.35, radius = 2.2, cable = .07, foot = .28, settle = .25;
static const double tau = 6.2831853071795864769;
typedef struct {
    double from, to;
} Contact;
typedef struct {
    double last, eliminated;
    int cleared, out, flash;
    unsigned safe;
} Jumper;
typedef struct {
    Jumper p[MAX_JUMPERS];
    int n, tick, pass, swoosh;
    unsigned alive;
    Contact contact;
    bool ladder;
} Match;

// Integrate the linearly increasing frequency, then invert it to get exact
// contact endpoints. Never sample collision from the rendered polyline.
static double cycles(double t) {
    double u = fmin(ramp, t);
    return u / start + .5 * u * u * (1 / fastest - 1 / start) / ramp + (t - u) / fastest;
}
static double time_at(double phase) {
    double limit = cycles(ramp);
    if (phase >= limit) {
        return ramp + (phase - limit) * fastest;
    }
    double a = (1 / fastest - 1 / start) / ramp;
    return 2 * phase / (1 / start + sqrt(1 / (start * start) + 2 * a * phase));
}
static Contact interval(int pass) {
    double half = asin((foot + cable) / radius) / tau;
    return (Contact){time_at(pass + .5 - half), time_at(pass + .5 + half)};
}
static double height(double age) {
    double t = age / air;
    return t > 0 && t < 1 ? 4 * apex * t * (1 - t) : 0;
}
static bool clears(Contact hit, double at) {
    double minimum = pivot + cable - sqrt(radius * radius - (foot + cable) * (foot + cable));
    return height(hit.from - at) > minimum && height(hit.to - at) > minimum;
}
static bool jump(Match *g, int i, double at) {
    Jumper *p = g->p + i;
    if (p->out >= 0 || at - p->last + 1.e-9 < air) {
        return false;
    }
    p->last = at;
    // At the fastest speed a new jump can overlap the prior pass's decision
    // window. Keep both verdicts even when the animation has already restarted.
    if (clears(g->contact, at)) {
        p->safe |= 1;
    }
    if (at + air >= g->contact.to && clears(interval(g->pass + 1), at)) {
        p->safe |= 2;
    }
    return true;
}
static void bindings(const LcPregameContext *context, LcBindings *b) {
    (void)context;
    lc_bind(b, "jump", ACTION, LC_KEY_SPACE, LC_KEY_MOUSE_LEFT);
    lc_bind(b, "reset", RECALL, 'R', 0);
}
// The Unity editor's perfect opponent is useful for practicing the capped speed.
// Keep it out of scored rounds so a single human can still win.
static void tutorial(const LcPregameContext *ctx, LcTutorial *t) {
    for (int i = 0; i < 2; i++) {
        LcGuideBlock *b = lc_guide_add(
            t, LC_GUIDE_CHOICE, i ? "Practice with a perfect final bot" : "Practice with ordinary bots");
        if (b) {
            b->id = 1;
            b->value = i;
            b->selected = ctx->settings.round.value[0] == i;
        }
    }
}
static LcConfigureResult choose(const LcPregameContext *ctx, const LcTutorialAction *a, LcSettings *s) {
    if (a->session != ctx->session || a->round != ctx->round || ctx->local >= LC_PLAYERS ||
        a->player != ctx->players[ctx->local].id || a->id != 1 || (a->value != 0 && a->value != 1)) {
        return LC_REJECT_CHANGE;
    }
    s->round.value[0] = a->value;
    return LC_RESTART_PRACTICE;
}
static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    Match *g = state;
    *g = (Match){.n = (int)lc_clamp(r->count, 1, MAX_JUMPERS),
                 .contact = interval(0),
                 .ladder = r->practice && context && context->settings.round.value[0] == 1};
    for (int i = 0; i < g->n; i++) {
        g->alive |= 1u << i;
        g->p[i] = (Jumper){.last = -100, .out = -1};
        lc_points(r, i, 0);
    }
}
static void finish(Match *g, LcRound *r, unsigned winners) {
    for (int i = 0; i < g->n; i++) {
        const Jumper *p = g->p + i;
        int place = 1;
        if (!(winners & (1u << i))) {
            for (int j = 0; j < g->n; j++) {
                if ((winners & (1u << j)) || g->p[j].out > p->out) {
                    place++;
                }
            }
        }
        lc_place(r, i, place);
        lc_stat(r, i, 0, "Cleared", "%d", p->cleared);
        lc_stat(r, i, 1, "Survived", "%.1fs", p->out < 0 ? g->contact.to : p->eliminated);
    }
    lc_share_win(r, winners);
    lc_highlight(r, r->winner, g->alive ? "Last jumper" : "Photo finish", 98);
    lc_sound(r, "victory");
}
static void resolve(Match *g, LcRound *r) {
    unsigned before = g->alive;
    for (int i = 0; i < g->n; i++) {
        Jumper *p = g->p + i;
        if (p->out >= 0) {
            continue;
        }
        if (p->safe & 1) {
            lc_points(r, i, ++p->cleared);
            if (p->cleared == 10 && !r->practice) {
                lc_badge(r, i);
            }
        } else {
            p->out = g->pass;
            p->eliminated = g->contact.to;
            p->flash = g->tick;
            g->alive &= ~(1u << i);
        }
        p->safe >>= 1;
    }
    if (g->alive != before) {
        lc_sound(r, "burn");
    }
    if (!(g->alive & (g->alive - 1))) {
        finish(g, r, g->alive ? g->alive : before);
    } else {
        g->contact = interval(++g->pass);
    }
}
static void step(void *state, LcRound *r) {
    Match *g = state;
    if (r->practice && (r->pressed & RECALL)) {
        bool ladder = g->ladder;
        initialize(g, r, NULL);
        g->ladder = ladder;
    }
    double t = ++g->tick / 60.;
    lc_loop_at(r, 0, "crackle", (LcVec){0, 2.1f, 0}, 25, 40, .18f, 1);
    if (g->p->out < 0 && t - g->p->last >= air - 1.e-9 && t - g->p->last < air + 1. / 60 - 1.e-9) {
        lc_sound(r, "land");
    }
    if ((r->pressed & ACTION) && jump(g, 0, t)) {
        lc_sound(r, "jump");
    }
    // The source's local opponents stop after successively longer streaks.
    double ideal = (g->contact.from + g->contact.to - air) * .5;
    for (int i = 1; i < g->n; i++) {
        double due = ideal;
        if (g->ladder) {
            due += (1 - i / (g->n - 1.)) * (.035 + g->pass * .018);
        } else if (g->pass >= 8 + 3 * i) {
            continue;
        }
        if (t >= due && g->p[i].last < due - .01) {
            jump(g, i, g->ladder ? due : t);
        }
    }
    int lap = (int)(cycles(t) + .5);
    if (lap != g->swoosh) {
        lc_sound(r, "whoosh");
        g->swoosh = lap;
    }
    if (t >= g->contact.to + settle) {
        resolve(g, r);
    }
}
#include "view.h"
LC_GAME(.id = "hot_rope", .state_size = sizeof(Match), .bindings = bindings, .tutorial = tutorial,
        .configure = choose, .initialize = initialize, .step = step, .draw = draw,
        .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Light feet",
        .description = "Clear ten rope passes.")
