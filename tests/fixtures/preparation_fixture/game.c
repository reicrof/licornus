#include <licornus/game.h>
#undef NDEBUG /* Fixture checks also run in optimized SDK packages. */
#include <assert.h>
/* Contract fixture: dynamic roster story, protected reveal, configuration cards,
 * numeric setup, a custom 2D practice surface and a separate live state. */
typedef struct {
    float x;
    unsigned ticks, frames, sends;
    LcInput input;
    float dx, total_dx;
} Practice;
typedef struct {
    unsigned begins, ends;
} Story;
typedef struct {
    float selected, speed, latency;
    unsigned sends, mode;
    LcInput input;
} Game;
static void tutorial(const LcPregameContext *c, LcTutorial *t) {
    snprintf(t->objective, sizeof t->objective, "Practice a control, then choose a round setting.");
    LcGuideBlock *b = lc_guide_add(t, LC_GUIDE_NUMBER, "Round target");
    b->id = 7;
    b->value = c->settings.round.value[0];
    b->minimum = 0;
    b->maximum = 10;
    b->increment = 1;
    b = lc_guide_add(t, LC_GUIDE_CARD, "Roster-dependent role briefing");
    snprintf(b->detail, sizeof b->detail, "%u participants. Role reveals are required every round.",
             c->count);
    b = lc_guide_add(t, LC_GUIDE_CHOICE, "Fast mode");
    b->id = 8;
    b->value = 1;
    b->selected = c->settings.round.value[1] == 1;
}
static void settings(const LcPregameContext *c, LcSettings *out) {
    if (!out->local.revision) {
        out->local.value[0] = 1;
    }
    out->round.value[0] = lc_clamp(out->round.value[0], 0, c->count);
    out->local.value[0] = lc_clamp(out->local.value[0], .5f, 2.5f);
    out->local.value[1] = lc_clamp(out->local.value[1], -100, 100);
}
static void bindings(const LcPregameContext *c, LcBindings *out) {
    if (c->settings.round.value[2] == 5) {
        return; // Exercise the profile fallback through physical window input.
    }
    if (c->settings.round.value[2] == 1) {
        // One Plane: twelve semantic actions with a reproducible local key layout.
        static const char *names[] = {"pitch_down",  "pitch_up",     "roll_left",   "roll_right",
                                      "rudder_left", "rudder_right", "throttle_up", "throttle_down",
                                      "flaps_out",   "flaps_in",     "gear",        "brakes"};
        unsigned letters[26], seed = c->seed ^ (unsigned)c->players[c->local].id;
        lc_shuffle(&seed, letters, 26);
        // Include P to cover a game action sharing the optional HUD shortcut.
        for (unsigned k = 12; k < 26; ++k) {
            if (letters[k] == 'P' - 'A') {
                unsigned previous = letters[0];
                letters[0] = letters[k];
                letters[k] = previous;
                break;
            }
        }
        for (unsigned k = 0; k < 12; ++k) {
            lc_bind(out, names[k], 1u << k, 'A' + letters[k], 0);
        }
    } else if (c->settings.round.value[2] == 4) {
        lc_bind(out, "send", ACTION, LC_KEY_MOUSE_LEFT, LC_KEY_SPACE);
        lc_bind(out, "sprint", SPRINT, LC_KEY_SHIFT, 0);
        lc_bind(out, "control", GUARD, LC_KEY_CONTROL, 0);
        lc_bind(out, "alt", RECALL, LC_KEY_ALT, 0);
        lc_bind(out, "vote_one", 1u << 12, LC_KEY_F1, 0);
        lc_bind(out, "vote_two", 1u << 13, LC_KEY_F2, 0);
        lc_bind(out, "vote_three", 1u << 14, LC_KEY_F3, 0);
        lc_bind(out, "spectate", 1u << 15, LC_KEY_TAB, 0);
        lc_bind(out, "previous", 1u << 16, '[', 0);
        lc_bind(out, "next", 1u << 17, ']', 0);
    } else {
        lc_bind(out, "left", LEFT, 'A', LC_KEY_LEFT);
        lc_bind(out, "right", RIGHT, 'D', LC_KEY_RIGHT);
        lc_bind(out, "send", ACTION, LC_KEY_SPACE, LC_KEY_ENTER);
    }
}
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *a, LcSettings *out) {
    if (a->session != c->session || a->round != c->round || a->player != c->players[c->local].id) {
        return LC_REJECT_CHANGE;
    }
    if (a->id == 7 && a->value >= 0 && a->value <= 10) {
        out->round.value[0] = a->value;
    } else if (a->id == 8) {
        out->round.value[1] = a->value;
    } else if (a->id == 9 && a->value >= 0 && a->value <= 5) {
        out->round.value[2] = a->value;
    } else if (a->id == 10 && a->value >= .5f && a->value <= 2.5f) {
        out->local.value[0] = a->value;
        return LC_APPLY_CHANGE;
    } else if (a->id == 11 && a->value >= -100 && a->value <= 100) {
        out->local.value[1] = a->value;
        return LC_APPLY_CHANGE;
    } else {
        return LC_REJECT_CHANGE;
    }
    return LC_RESTART_PRACTICE;
}
static void practice_step(void *data, const LcPregameContext *c, const LcInput *in, float dt) {
    (void)c;
    Practice *p = data;
    ++p->frames;
    p->input = *in;
    if (!in->active) {
        return;
    }
    p->x = lc_clamp(p->x + ((in->held & RIGHT) ? dt : 0) - ((in->held & LEFT) ? dt : 0), 0, .8f);
    if (in->pressed & ACTION) {
        p->x = .4f;
        ++p->sends;
    }
    p->dx = in->yaw;
    p->total_dx += p->dx;
    ++p->ticks;
}
static void practice_draw(const void *data, const LcPregameContext *c, LcScene *s,
                          LcPresentationOverlay *o) {
    const Practice *p = data;
    lc_heading(s, "Practice %u sends %u dx %.3f total %.3f speed %.2f aspect %.4f", p->ticks, p->sends,
               p->dx, p->total_dx, c->settings.local.value[0], c->surface.aspect);
    s->reticleX = c->surface.width;
    s->reticleY = c->surface.height;
    s->meter = p->ticks;
    if (c->settings.round.value[2] == 4) {
        s->customReticle = true;
        s->reticleX = p->input.pointer.x;
        s->reticleY = p->input.pointer.y;
        lc_detail(s, "active %d inside %d dx %.1f dy %.1f wheel %.1f", p->input.active,
                  p->input.pointer.inside, p->input.pointer.dx, p->input.pointer.dy,
                  p->input.pointer.wheel);
    }
    lc_camera(s, 0, 2, 5, 0, -.2f, .8f);
    lc_overlay_add(o, LC_OVERLAY_RECT, (LcRect){0, 0, 1, 1}, "")->color = 0x112233;
    lc_overlay_add(o, LC_OVERLAY_RECT, (LcRect){p->x, .4f, .15f, .2f}, "")->color = 0xffcc44;
    lc_overlay_add(o, LC_OVERLAY_TEXT, (LcRect){.05f, .05f, .9f, .2f}, "A/D move; Enter centers the square")
        ->size = 40;
}
static bool ready(const LcPregameContext *c, const void *data, char *reason, size_t capacity) {
    (void)c;
    if (!data || !((const Practice *)data)->frames) {
        snprintf(reason, capacity, "Preparing the exercise");
        return false;
    }
    return true;
}
static LcPregameTiming timing(const LcPregameContext *c) {
    if (c->settings.round.value[2] == 3) {
        return (LcPregameTiming){10, 0, 7, 0};
    }
    if (c->settings.round.value[2] == 1 || c->settings.round.value[2] == 2 ||
        c->settings.round.value[2] >= 4) {
        return lc_pregame_timing(0, 0);
    }
    return (LcPregameTiming){c->count * 2.f, 1, c->count * 2.f, 0};
}
static void begin(void *data, const LcPregameContext *c, LcPrepPhase phase) {
    (void)c;
    (void)phase;
    ++((Story *)data)->begins;
}
static void end(void *data, const LcPregameContext *c, LcPrepPhase phase, LcPresentationEnd why) {
    (void)c;
    (void)phase;
    (void)why;
    ++((Story *)data)->ends;
}
static void presentation(const void *data, const LcPregameContext *c, const LcPresentationTime *t,
                         LcScene *s, LcPresentationOverlay *o) {
    (void)data;
    lc_camera(s, 0, 2, 5, 0, -.2f, .8f);
    // A known world point (1,3,0) projects onto this normalized marker.
    lc_camera(s, 0, 2, 5, 0, 0, .8f);
    s->orthoHeight = 8;
    lc_overlay_add(o, LC_OVERLAY_RECT, (LcRect){0, 0, 1, 1}, "")->color = 0xcc2277;
    lc_overlay_add(o, LC_OVERLAY_RECT,
                   (LcRect){.5f + 1 / (8 * c->surface.aspect) - .01f, .365f, .02f, .02f}, "")
        ->color = 0x22cc77;
    LcOverlayItem *label = lc_overlay_add(o, LC_OVERLAY_TEXT, (LcRect){.1f, .2f, .8f, .3f}, "");
    if (t->phase == LC_PREP_CINEMATIC) {
        snprintf(label->text, sizeof label->text, "Meet %s",
                 c->players[(unsigned)(t->elapsed / 2) % c->count].name);
    } else {
        snprintf(label->text, sizeof label->text, "Your required role reveal. Target: %.0f",
                 c->settings.round.value[0]);
    }
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    assert(!r->practice);
    Game *game = data;
    game->selected = settings->round.value[0];
    game->mode = settings->round.value[2];
    game->speed = settings->local.value[0];
    game->latency = settings->local.value[1];
}
static void step(void *data, LcRound *r) {
    Game *game = data;
    game->input = lc_input(r);
    game->sends += !!(r->pressed & ACTION);
    if (game->mode < 4 && r->tick > 60) {
        lc_win(r, 0);
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    assert(!r->practice);
    const Game *game = data;
    s->minimalHud = true;
    lc_camera(s, 100 + game->selected, 2, 5, 0, -.2f, .8f);
    lc_heading(s, "Target %.0f sends %u speed %.2f latency %.0f", game->selected, game->sends, game->speed,
               game->latency);
    if (game->mode >= 4) {
        lc_camera(s, 0, 4, 5, 0, -.6f, 1.f);
        s->customReticle = true;
        s->reticleX = game->input.pointer.x;
        s->reticleY = game->input.pointer.y;
        s->clickCenter = (LcVec){0};
        s->clickRadius = 1;
        lc_detail(s, "active %d inside %d dx %.1f dy %.1f wheel %.1f", game->input.active,
                  game->input.pointer.inside, game->input.pointer.dx, game->input.pointer.dy,
                  game->input.pointer.wheel);
    }
}
LC_GAME(.id = "preparation_fixture", .state_size = sizeof(Game), .step = step, .draw = draw,
        .badge = "Fixture", .description = "Test only", .tutorial = tutorial, .configure = configure,
        .initialize = initialize, .settings = settings, .bindings = bindings, .ready = ready,
        .practice = {.mode = LC_CUSTOM_PRACTICE,
                     .state_size = sizeof(Practice),
                     .step = practice_step,
                     .draw = practice_draw},
        .cinematic = {.policy = LC_FIRST_PER_SESSION,
                      .state_size = sizeof(Story),
                      .timing = timing,
                      .begin = begin,
                      .draw = presentation,
                      .end = end})
