#include <licornus/game.h>
#include "runner.h"
typedef struct {
    float at, time;
} Spill;
typedef struct {
    Runner runner;
    Action action;
    float gait, lift, wetEnd, pulse, next, limit, caution;
    unsigned gulps, pulses, prints;
    bool drinking, inside, resting;
    Spill pools[16];
    float foot[32];
} Lane;
typedef struct {
    Lane lane[LC_PLAYERS];
    float reveal;
    int winner;
} Mile;
static void bindings(const LcPregameContext *context, LcBindings *b) {
    (void)context;
    b->startHeld = ACTION | BOOST | SPRINT;
    lc_bind(b, "drink", ACTION, 'E', 0);
    lc_bind(b, "run", BOOST, 'W', LC_KEY_UP);
    lc_bind(b, "walk", SPRINT, LC_KEY_SHIFT, 0);
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Mile *m = data;
    m->winner = -1;
    for (unsigned i = 1; i < r->count; ++i) {
        Lane *l = m->lane + i;
        l->next = .2f + .01f * lc_rand(r, 130);
        l->limit = .52f + lc_rand(r, 57) * .01f;
        l->caution = .08f + lc_rand(r, 37) * .01f;
    }
}
static Action bot(Lane *l, LcRound *r) {
    const Runner *p = &l->runner;
    if (r->time < l->next) {
        return l->action;
    }
    l->next = r->time + .15f + lc_rand(r, 32) * .01f;
    if (p->penalty) {
        return REST;
    }
    if (p->progress >= 40) {
        return DRINK;
    }
    if (p->drunk < 1 && (p->drunk < .45f || p->stomach < .22f || l->action == DRINK)) {
        return DRINK;
    }
    if (p->nausea > l->limit && p->stomach > .06f) {
        l->resting = true;
    } else if (p->nausea < l->caution || p->stomach < .05f) {
        l->resting = false;
    }
    return l->resting ? WALK : RUN;
}
static void marks(Lane *l, LcRound *r, unsigned i, bool sick, bool audible, float previous) {
    Runner *p = &l->runner;
    if (sick) {
        l->pools[(p->vomits - 1) % 16] = (Spill){lc_clamp(p->progress + .8f, .65f, 39.35f), r->time};
        if (audible) {
            lc_sound(r, "rush");
        }
        lc_highlight(r, i, "Lost the last drink", 42 + p->vomits);
    }
    if (p->vomits) {
        float elapsed = r->time - l->pools[(p->vomits - 1) % 16].time;
        if (audible && lc_crossed(elapsed, .55f, r->dt)) {
            lc_sound(r, "splash");
        }
    }
    if (p->progress <= previous || !p->speed) {
        return;
    }
    int before = (int)(l->gait * 2);
    l->gait += r->dt * (1.25f + 1.35f * lc_clamp((p->speed - 6) / 44, 0, 1)) * fminf(1, p->speed / 6);
    int foot = (int)(l->gait * 2);
    if (foot == before) {
        return;
    }
    bool inside = false;
    for (unsigned k = 0; k < p->vomits && k < 16; k++) {
        Spill v = l->pools[k];
        if (r->time - v.time >= .55f && fabsf(p->progress - v.at) <= .34f) {
            inside = true;
        }
    }
    if (inside && !l->inside) {
        l->wetEnd = p->progress + 4.32f;
    }
    l->inside = inside;
    if (p->progress < l->wetEnd) {
        l->foot[l->prints++ % 32] = (foot % 2 ? 1 : -1) * p->progress;
        if (!i) {
            lc_sound(r, foot % 2 ? "wet1" : "wet2");
        }
    }
}
static void sip(Lane *l, LcRound *r, unsigned i, bool drinking) {
    l->lift = lc_clamp(l->lift + (drinking ? 1 : -1) * r->dt, 0, .379f);
    if (!i && drinking) {
        if (!l->drinking) {
            unsigned take = l->gulps++ % 3;
            lc_sound(r, take == 0 ? "gulp1" : take == 1 ? "gulp2" : "gulp3");
            l->pulses = take ? 0 : 4;
            l->pulse = r->time + .678f;
        } else if (l->pulses && r->time >= l->pulse) {
            lc_sound(r, "gulp1");
            l->pulses--;
            l->pulse += .678f;
        }
    }
    l->drinking = drinking;
}
static void step(void *data, LcRound *r) {
    Mile *m = data;
    if (m->winner >= 0) {
        if (r->time >= m->reveal + 2.25f) {
            float progress[LC_PLAYERS];
            for (unsigned i = 0; i < r->count; i++) {
                const Runner *p = &m->lane[i].runner;
                progress[i] = p->progress;
                lc_stat(r, i, 0, "Distance", "%.0f m", p->progress * 12.5f);
                lc_stat(r, i, 1, "Beer drunk", "%.0f%%", 100 * p->drunk);
                lc_stat(r, i, 2, "Vomits", "%u", p->vomits);
            }
            lc_rank_progress(r, progress, m->winner);
            lc_win(r, m->winner);
        }
        return;
    }
    unsigned sick = 0, first = 0, lead = 0;
    Action action = r->held & ACTION ? DRINK : r->held & BOOST ? RUN : r->held & SPRINT ? WALK : REST;
    for (unsigned i = 0; i < r->count; i++) {
        Lane *l = m->lane + i;
        Runner *p = &l->runner, before = *p;
        l->action = i ? bot(l, r) : action;
        advance(p, l->action, r->dt);
        sip(l, r, i, p->drunk > before.drunk);
        if (p->vomits != before.vomits) {
            sick |= 1u << i;
        }
        marks(l, r, i, p->vomits != before.vomits,
              hypotf(1.1f * i, p->progress - m->lane->runner.progress) < 3, before.progress);
        if (p->drunk >= 1 && before.drunk < 1) {
            first |= 1u << i;
        }
        if (p->progress > m->lane[lead].runner.progress) {
            lead = i;
        }
        if (finished(p) && m->winner < 0) {
            m->winner = i;
        }
    }
    if (!r->badges) {
        r->badges = first;
    }
    // Apply the same-tick splash set after all lanes have advanced.
    for (unsigned i = 0; i < r->count; ++i) {
        if (sick & (1u << i)) {
            for (unsigned j = 0; j < r->count; ++j) {
                if (i != j) {
                    Runner *p = &m->lane[j].runner;
                    float dx = ((float)i - j) * 1.1f;
                    if (!finished(p)) {
                        nausea(p, sympathy(dx, m->lane[i].runner.progress - p->progress));
                    }
                }
            }
        }
    }
    if (m->winner < 0 && r->time >= 90) {
        m->winner = lead;
    }
    if (m->winner >= 0) {
        m->reveal = r->time;
        lc_highlight(r, m->winner,
                     finished(&m->lane[m->winner].runner) ? "Finished race and beer"
                                                          : "Farthest at time limit",
                     100);
    }
}
#include "course.h"
LC_GAME(.id = "beer_miles", .state_size = sizeof(Mile), .initialize = initialize, .step = step,
        .draw = draw, .bindings = bindings, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION, .timing = intro_timing, .draw = intro_draw},
        .badge = "Drinking Master", .description = "Be the first to empty the glass.")
