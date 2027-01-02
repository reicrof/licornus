#include "host.h"

static void end_phase(App *a, LcPrepPhase phase, LcPresentationEnd why) {
    const LcCinematic *c = &current(a)->game->cinematic;
    if (!a->prep.presentationActive) {
        return;
    }
    if (c->end) {
        c->end(a->prep.presentation, &a->prep.context, phase, why);
    }
    a->prep.presentationActive = false;
    clear_cues(a);
    falls_clear(a);
}
static void begin_phase(App *a) {
    LcPrepPhase phase = a->prep.flow.phase;
    if (phase != LC_PREP_CINEMATIC && phase != LC_PREP_BRIEFING) {
        return;
    }
    const LcCinematic *c = &current(a)->game->cinematic;
    if (!c->draw) {
        return;
    }
    a->prep.presentationActive = true;
    a->prep.presentationTick = 0;
    a->prep.presentationPrevious = -FW_TICK_DT;
    if (c->begin) {
        c->begin(a->prep.presentation, &a->prep.context, phase);
    }
}
void preparation_focus(App *a, bool focus) {
    focus = focus && a->prep.configured && a->prep.practiceStarted &&
            a->prep.loading.state == LC_LOAD_READY && a->prep.context.resources == LC_LOAD_READY &&
            (current(a)->game->practice.mode != LC_CUSTOM_PRACTICE || a->prep.customPracticeActive);
    if (a->prep.focused == focus) {
        return;
    }
    a->prep.focused = focus;
    if (focus) {
        a->inputLost = false;
    }
    controls_clear(a);
}
static void end_practice(App *a) {
    if (a->prep.customPracticeActive) {
        const LcPractice *p = &current(a)->game->practice;
        if (p->end) {
            p->end(a->prep.practiceState, &a->prep.context);
        }
        a->prep.customPracticeActive = false;
    }
    a->prep.practiceStarted = false;
    free(a->prep.practiceState);
    a->prep.practiceState = NULL;
    preparation_focus(a, false);
}
static void end_preflight(App *a) {
    if (a->prep.preflightActive && current(a)->game->preparation.end) {
        current(a)->game->preparation.end(a->prep.preflight, &a->prep.context);
    }
    a->prep.preflightActive = false;
    free(a->prep.preflight);
    a->prep.preflight = NULL;
    a->prep.context.prepared = NULL;
}
static void begin_preflight(App *a) {
    const LcPreflight *p = &current(a)->game->preparation;
    a->prep.loading = (LcLoading){.state = p->poll ? LC_LOAD_PENDING : LC_LOAD_READY};
    if (!p->poll) {
        return;
    }
    a->prep.preflight = calloc(1, p->state_size ? p->state_size : 1);
    if (!a->prep.preflight) {
        a->prep.loading.state = LC_LOAD_FAILED;
        SET(a->prep.loading.reason, "Cannot allocate preparation. Start to retry.");
        return;
    }
    a->prep.preflightActive = true;
    a->prep.context.prepared = a->prep.preflight;
    if (p->begin) {
        p->begin(a->prep.preflight, &a->prep.context);
    }
}
void preparation_close(fw_game_t *g) {
    App *a = g->state;
    if (current(a) && current(a)->game) {
        end_phase(a, a->prep.flow.phase, LC_ABORTED);
        end_practice(a);
        end_preflight(a);
    }
    audio_stop_tracks(a);
    free(a->prep.presentation);
    a->prep.presentation = NULL;
    a->prep.flow.phase = LC_PREP_CLOSED;
    a->prep.overlay.count = 0;
    a->intro = false;
}
void preparation_context(App *a) {
    LcPregameContext *c = &a->prep.context;
    c->session = a->prep.session.id;
    c->game_id = current(a)->id;
    c->count = (a->current == STUDIO_SLOT ? a->lab.bots : a->bots) + 1;
    c->local = 0;
    c->authority = true;
    c->prepared = a->prep.preflight;
    c->audio_assets = a->audioAssets;
    c->audio_asset_count = current(a)->effectCount;
    c->reduced_motion = a->profile.reducedMotion;
    c->round_info = (LcRoundInfo){.count = c->count,
                              .seed = c->seed,
                              .dt = FW_TICK_DT,
                              .winner = -1,
                              .capabilities = current(a)->capabilities,
                              .logo = a->profile.value[LOGO]};
    c->round_info.audio = a->audioFrame;
    memcpy(c->round_info.color, a->colors, sizeof c->round_info.color);
    round_metals(a, c->round_info.metal);
    for (unsigned k = 0; k < c->count; ++k) {
        c->players[k] = (LcParticipant){
            .id = k + 1, .color = a->colors[k], .human = k == 0, .connected = true, .participant = true};
        if (!k) {
            SET(c->players[k].name, "%s", a->profile.name);
        } else {
            SET(c->players[k].name, "Bot %u", k);
        }
    }
}
void preparation_guide(App *a) {
    Item *i = current(a);
    a->prep.guide = i->tutorial ? *i->tutorial : (LcTutorial){0};
    if (!a->prep.guide.count) {
        lc_guide_control(&a->prep.guide, i->controls, "", LC_GESTURE_PRESS);
    }
    if (i->game->tutorial) {
        i->game->tutorial(&a->prep.context, &a->prep.guide);
    }
    if (a->prep.guide.count > LC_GUIDE_BLOCKS) {
        a->prep.guide.count = LC_GUIDE_BLOCKS;
    }
}
static void begin_practice(fw_game_t *g) {
    App *a = g->state;
    const LcGame *game = current(a)->game;
    const LcPractice *p = &game->practice;
    a->prep.practiceTick = 0;
    a->prep.practiceStarted = true;
    if (p->mode == LC_CUSTOM_PRACTICE) {
        a->prep.practiceState = calloc(1, p->state_size ? p->state_size : 1);
        if (!a->prep.practiceState) {
            report(a, NULL, "Practice is unavailable: allocation failed. Start to retry.");
            return;
        }
        a->prep.customPracticeActive = true;
        if (p->begin) {
            p->begin(a->prep.practiceState, &a->prep.context);
        }
    }
    controls_refresh(a);
    preparation_draw(a);
}
static bool commit_settings(App *a, LcSettings draft) {
    LcSettings *old = &a->prep.context.settings;
    if (!prep_settings_valid(&draft)) {
        report(a, NULL, "Game supplied invalid settings");
        return false;
    }
    bool roundChanged = memcmp(draft.round.value, old->round.value, sizeof draft.round.value) != 0;
    bool localChanged = memcmp(draft.local.value, old->local.value, sizeof draft.local.value) != 0;
    draft.round.revision = old->round.revision + (!old->round.revision || roundChanged);
    draft.local.revision = old->local.revision + (!old->local.revision || localChanged);
    LcPregameContext context = a->prep.context;
    context.settings = draft;
    LcBindings bindings;
    if (!resolve_bindings(a, &context, &bindings)) {
        return false;
    }
    if (memcmp(&bindings, &a->gameBindings, sizeof bindings)) {
        controls_clear(a);
    }
    a->gameBindings = bindings;
    bool persist = localChanged || (current(a)->game->settings && !old->local.revision);
    *old = draft;
    if (persist) {
        store_preferences(a, current(a)->id, &draft.local);
    }
    return true;
}
static void reset_practice(fw_game_t *g) {
    App *a = g->state;
    end_practice(a);
    audio_stop_tracks(a);
    if (a->prep.loading.state != LC_LOAD_READY || a->prep.context.resources != LC_LOAD_READY) {
        return;
    }
    a->timer = 0;
    reset_round(g, true, lc_draw(&a->prep.practiceSeed, 0x7fffffff));
    begin_practice(g);
}
/* Preparation exists independently of any exercise, and stays alive through
 * live initialization/presentation. No asynchronous pointer enters a checkpoint. */
static void poll_preflight(fw_game_t *g, bool restart) {
    App *a = g->state;
    if (!a->prep.configured) {
        return;
    }
    bool refresh = audio_prepare(a);
    const LcPreflight *p = &current(a)->game->preparation;

    if (p->poll && a->prep.preflightActive && a->prep.loading.state != LC_LOAD_FAILED) {
        LcSettings draft = a->prep.context.settings;
        LcLoading next = p->poll(a->prep.preflight, &a->prep.context, &draft);
        next.reason[sizeof next.reason - 1] = 0;
        bool changed =
            memcmp(draft.round.value, a->prep.context.settings.round.value, sizeof draft.round.value) ||
            memcmp(draft.local.value, a->prep.context.settings.local.value, sizeof draft.local.value);
        refresh |= next.refresh || next.state != a->prep.loading.state || changed;
        if ((unsigned)next.state > LC_LOAD_FAILED || ((changed || refresh) && !commit_settings(a, draft))) {
            next = (LcLoading){.state = LC_LOAD_FAILED};
            SET(next.reason, "Preparation supplied invalid status, settings or bindings");
        }
        a->prep.loading = next;
    }
    bool ready = a->prep.loading.state == LC_LOAD_READY && a->prep.context.resources == LC_LOAD_READY;
    if (!ready && a->prep.practiceStarted) {
        end_practice(a);
        audio_stop_tracks(a);
        clear_cues(a);
        falls_clear(a);
        a->scene = (LcScene){0};
    }
    // Loading completion and an explicit restart share one creation attempt.
    if (ready && (restart || !a->prep.practiceStarted)) {
        reset_practice(g);
    }
    if (refresh) {
        preparation_guide(a);
    }
}
void preparation_open(fw_game_t *g) {
    App *a = g->state;
    if (!a->prep.session.id) {
        prep_session_begin(&a->prep.session);
    }
    LcPregameContext previous = a->prep.context;
    bool reopening = a->prep.reopening;
    a->prep.configured = false;
    a->prep.reopening = false;
    a->prep.context =
        (LcPregameContext){.round = reopening ? previous.round : ++a->prep.session.next_round,
                           .seed = reopening ? previous.seed : pick(a, 0x7fffffff),
                           .settings = {.round = reopening ? previous.settings.round : (LcPreparation){0},
                                        .local = game_preferences(a, current(a)->id)}};
    a->prep.practiceSeed = a->prep.context.seed ^ 0x85ebca6bu;
    a->prep.flow = (PrepFlow){
        .session = a->prep.session.id, .round = a->prep.context.round, .phase = LC_PREP_TUTORIAL};
    a->prep.guideScroll = (fw_ui_scroll_t){0};
    a->prep.guideDetail = -1;
    a->prep.overlay.count = 0;
    preparation_context(a);
    preparation_surface(g);
    LcSettings draft = a->prep.context.settings;
    if (current(a)->game->settings) {
        current(a)->game->settings(&a->prep.context, &draft);
    }
    if (!commit_settings(a, draft)) {
        a->prep.guide = current(a)->tutorial ? *current(a)->tutorial : (LcTutorial){0};
        return;
    }
    a->prep.configured = true;
    begin_preflight(a);
    poll_preflight(g, false);
    preparation_guide(a);
}
void preparation_roster(fw_game_t *g, int bots) {
    App *a = g->state;
    if (a->screen != HOW || bots == a->bots) {
        return;
    }
    a->bots = bots;
    a->prep.reopening = true;
    start(g, a->current);
}
void preparation_action(fw_game_t *g, unsigned id, float value) {
    App *a = g->state;
    const LcGame *game = current(a)->game;
    if (a->screen != HOW || !a->prep.configured || !game->configure || !isfinite(value)) {
        return;
    }
    LcSettings draft = a->prep.context.settings;
    LcTutorialAction action = {a->prep.context.session, a->prep.context.round,
                               a->prep.context.players[a->prep.context.local].id, id, value};
    LcConfigureResult result = game->configure(&a->prep.context, &action, &draft);
    if (result != LC_APPLY_CHANGE && result != LC_RESTART_PRACTICE) {
        return;
    }
    const LcSettings *old = &a->prep.context.settings;
    if (!memcmp(draft.round.value, old->round.value, sizeof draft.round.value) &&
        !memcmp(draft.local.value, old->local.value, sizeof draft.local.value)) {
        return;
    }
    if (!commit_settings(a, draft)) {
        return;
    }
    if (a->prep.loading.state == LC_LOAD_FAILED) {
        end_preflight(a);
        begin_preflight(a);
    }
    poll_preflight(g, result == LC_RESTART_PRACTICE);
    preparation_guide(a);
}
void preparation_practice(fw_game_t *g) {
    App *a = g->state;
    const LcPractice *p = &current(a)->game->practice;
    a->prep.overlay.count = 0;
    poll_preflight(g, false);
    if (!a->prep.configured || !a->prep.practiceStarted) {
        a->scene = (LcScene){0};
        controls_consume(a);
        return;
    }
    controls_refresh(a);
    if (p->mode == LC_GAME_PRACTICE) {
        if (!a->round.inputActive) {
            release_loops(a);
            draw_round(a);
            return;
        }
        sample_round(a);
        if (a->round.winner != -1 && ++a->timer > RATE) {
            reset_round(g, true, lc_draw(&a->prep.practiceSeed, 0x7fffffff));
            a->timer = 0;
        }
    } else if (p->mode == LC_CUSTOM_PRACTICE && a->prep.customPracticeActive) {
        LcInput input = lc_input(&a->round);
        step_practice_with_falls(p, a->prep.practiceState, &a->prep.context, &input, FW_TICK_DT,
                                 fall_motion(a));
        a->scene = (LcScene){0};
        draw_practice_with_falls(p, a->prep.practiceState, &a->prep.context, &a->scene, &a->prep.overlay,
                                 fall_motion(a));
        submit_cues(a);
        ++a->prep.practiceTick;
        controls_consume(a);
    } else {
        a->scene = (LcScene){0};
    }
}
static void draw_presentation(App *a, LcPresentationTime time) {
    a->prep.overlay.count = 0;
    const LcCinematic *c = &current(a)->game->cinematic;
    time.previous = a->prep.presentationPrevious;
    time.dt = fmaxf(0, time.elapsed - fmaxf(0, time.previous));
    a->prep.presentationTime = time;
    a->prep.presentationPrevious = time.elapsed;
    step_presentation_with_falls(c, a->prep.presentation, &a->prep.context, &time, fall_motion(a));
    a->scene = (LcScene){0};
    draw_presentation_with_falls(c, a->prep.presentation, &a->prep.context, &time, &a->scene,
                                 &a->prep.overlay, fall_motion(a));
    ++a->prep.presentationTick;
    submit_cues(a);
}
void preparation_scene(App *a) {
    if (a->prep.presentationActive) {
        draw_presentation(a, prep_time(&a->prep.flow, FW_TICK_DT));
    } else {
        a->prep.overlay.count = 0;
        draw_round(a);
        a->scene.audio.count = 0;
        a->scene.burstCount = 0;
    }
}
void preparation_start(fw_game_t *g) {
    App *a = g->state;
    if (a->screen != HOW || !a->prep.configured) {
        return;
    }
    const LcGame *game = current(a)->game;
    LcPregameTiming timing = lc_pregame_timing(0, 0);
    preparation_context(a);
    if (a->prep.loading.state == LC_LOAD_FAILED) {
        end_preflight(a);
        begin_preflight(a);
    }
    if (a->prep.context.resources == LC_LOAD_FAILED) {
        // Retrying a device/resource is still the same pending round. Keep the
        // clock observed by preparation tasks; only the mixer gets recreated.
        double clock = a->audioFrame.clock;
        start_audio(a, current(a));
        a->audioFrame.clock = clock;
        audio_reconcile(a, 0);
    }
    poll_preflight(g, false);
    if (a->prep.loading.state != LC_LOAD_READY || a->prep.context.resources != LC_LOAD_READY) {
        report(a, NULL, "%s",
               a->prep.context.resources == LC_LOAD_FAILED ? "Audio loading failed. Start to retry."
               : *a->prep.loading.reason                   ? a->prep.loading.reason
                                                           : "Loading preparation resources");
        return;
    }
    if (game->practice.mode == LC_CUSTOM_PRACTICE && !a->prep.customPracticeActive) {
        begin_practice(g);
        if (!a->prep.customPracticeActive) {
            return;
        }
    }
    if (game->ready) {
        char reason[160] = "Preparation is not ready";
        const void *state = a->prep.customPracticeActive ? a->prep.practiceState : NULL;
        if (!game->ready(&a->prep.context, state, reason, sizeof reason)) {
            reason[sizeof reason - 1] = 0;
            report(a, NULL, "%s", reason);
            return;
        }
    }
    if (game->cinematic.timing) {
        timing = game->cinematic.timing(&a->prep.context);
    }
    if (!prep_timing_valid(timing)) {
        report(a, NULL, "Game supplied an invalid presentation duration");
        return;
    }
    bool show =
        game->cinematic.policy == LC_FIRST_PER_SESSION && !prep_consumed(&a->prep.session, game->id);
    PrepFlow flow;
    prep_flow_begin(&flow, a->prep.context.session, a->prep.context.round, timing, show);
    if (flow.phase == LC_PREP_CINEMATIC || flow.phase == LC_PREP_BRIEFING) {
        a->prep.presentation = calloc(1, game->cinematic.state_size ? game->cinematic.state_size : 1);
        if (!a->prep.presentation) {
            report(a, NULL, "Cannot allocate presentation");
            return;
        }
    }
    end_practice(a);
    audio_stop_tracks(a);
    reset_round(g, false, a->prep.context.seed);
    a->prep.flow = flow;
    prep_roster(&a->prep.flow, a->prep.context.players, a->prep.context.count);
    a->screen = COUNTDOWN;
    preparation_surface(g);
    a->prep.countdownCue = -1;
    a->intro = a->prep.flow.phase == LC_PREP_CINEMATIC;
    a->timer = (int)ceil(a->prep.flow.go_at * RATE);
    begin_phase(a);
    preparation_scene(a);
}
static void transition(App *a, LcPrepPhase old) {
    if (old == a->prep.flow.phase) {
        return;
    }
    if (old == LC_PREP_CINEMATIC) {
        prep_consume(&a->prep.session, current(a)->id);
    }
    if (a->prep.flow.skipped && old == LC_PREP_CINEMATIC) {
        audio_stop_tracks(a);
    }
    end_phase(a, old, a->prep.flow.skipped && old == LC_PREP_CINEMATIC ? LC_SKIPPED : LC_COMPLETED);
    begin_phase(a);
}
void preparation_online(App *a, const PrepFlow *flow) {
    LcPrepPhase old = a->prep.flow.phase;
    if ((flow->phase == LC_PREP_CINEMATIC || flow->phase == LC_PREP_BRIEFING) && !a->prep.presentation) {
        const LcCinematic *c = &current(a)->game->cinematic;
        a->prep.presentation = calloc(1, c->state_size ? c->state_size : 1);
        if (!a->prep.presentation) { report(a, NULL, "Cannot allocate online presentation"); return; }
    }
    a->prep.flow = *flow;
    transition(a, old);
    a->intro = flow->phase == LC_PREP_CINEMATIC;
    a->timer = (int)ceil(fmax(0, flow->go_at - flow->age) * RATE);
    int cue = (int)floor(flow->age - flow->countdown_start);
    if (cue >= 0 && cue < 3 && cue != a->prep.countdownCue) {
        play_feedback(a, a->start); a->prep.countdownCue = cue;
    }
    preparation_scene(a);
    if (flow->phase == LC_PREP_PLAYING) {
        free(a->prep.presentation); a->prep.presentation = NULL;
        a->prep.overlay.count = 0;
    }
}
void preparation_vote(fw_game_t *g) {
    App *a = g->state;
    PrepFlow *f = &a->prep.flow;
    if (a->screen != COUNTDOWN || f->phase != LC_PREP_CINEMATIC) {
        return;
    }
    prep_vote(f, f->session, f->round, a->prep.context.players[0].id);
    LcPrepPhase old = f->phase;
    prep_skip(f);
    transition(a, old);
    if (old != f->phase) {
        a->prep.countdownCue = -1;
        preparation_scene(a);
    }
    a->intro = f->phase == LC_PREP_CINEMATIC;
    a->timer = (int)ceil(fmax(0, f->go_at - f->age) * RATE);
}
void preparation_tick(fw_game_t *g) {
    App *a = g->state;
    PrepFlow *f = &a->prep.flow;
    LcPrepPhase old = f->phase;
    prep_roster(f, a->prep.context.players, a->prep.context.count);
    prep_skip(f);
    transition(a, old);
    /* Visit every nonempty phase, even when two boundaries fall within one
     * fixed tick. The outgoing callback receives its final sample before end. */
    double remaining = FW_TICK_DT;
    while (remaining > 0 && f->phase != LC_PREP_PLAYING) {
        old = f->phase;
        double boundary = old == LC_PREP_CINEMATIC  ? f->cinematic_end
                          : old == LC_PREP_BRIEFING ? f->briefing_end
                                                    : f->go_at;
        double dt = fmin(remaining, fmax(0, boundary - f->age));
        prep_advance(f, dt);
        if (old != f->phase && a->prep.presentationActive) {
            PrepFlow outgoing = *f;
            outgoing.phase = old;
            outgoing.age = boundary;
            draw_presentation(a, prep_time(&outgoing, FW_TICK_DT));
        }
        transition(a, old);
        remaining -= dt;
    }
    a->intro = f->phase == LC_PREP_CINEMATIC;
    a->timer = (int)ceil(fmax(0, f->go_at - f->age) * RATE);
    int cue = (int)floor(f->age - f->countdown_start);
    if (cue >= 0 && cue < 3 && cue != a->prep.countdownCue) {
        play_feedback(a, a->start);
        a->prep.countdownCue = cue;
    }
    preparation_scene(a);
    if (f->phase == LC_PREP_PLAYING) {
        prep_consume(&a->prep.session, current(a)->id);
        free(a->prep.presentation);
        a->prep.presentation = NULL;
        a->prep.overlay.count = 0;
        a->screen = LIVE;
        preparation_focus(a, false);
        controls_begin_live(a);
    }
}

void preparation_surface(const fw_game_t *g) {
    App *a = g->state;
    fw_viewport_t viewport = fw_game_viewport(g);
    float width = viewport.width > 0 ? viewport.width : 1280;
    float height = viewport.height > 0 ? viewport.height : 720;
    bool embedded = a->screen == HOW && !in_playground(a) && current(a) &&
                    current(a)->game->practice.mode != LC_NO_PRACTICE;
    a->prep.context.surface = prep_surface(width, height, embedded, &a->prep.viewport);
    a->prep.sourceView.viewport = viewport;
    a->prep.sourceView.viewport.width = width;
    a->prep.sourceView.viewport.height = height;
    a->scale = fminf(width / 1280, height / 720);
    a->xoff = (width - 1280 * a->scale) / 2;
    a->yoff = (height - 720 * a->scale) / 2;
    controls_refresh(a);
}
/* Draw may run again after a resize without a simulation tick. Cues are only
 * submitted by the tick path; redraw never advances state or audio. */
void preparation_draw(App *a) {
    Item *item = current(a);
    if (!item || !item->game || in_playground(a)) {
        return;
    }
    if (a->screen == HOW) {
        a->prep.overlay.count = 0;
        if (!a->prep.configured || !a->prep.practiceStarted) {
            a->scene = (LcScene){0};
            return;
        }
        const LcPractice *p = &item->game->practice;
        if (p->mode == LC_CUSTOM_PRACTICE && a->prep.customPracticeActive) {
            a->scene = (LcScene){0};
            draw_practice_with_falls(p, a->prep.practiceState, &a->prep.context, &a->scene,
                                     &a->prep.overlay, fall_motion(a));
        } else if (p->mode == LC_GAME_PRACTICE) {
            draw_round(a);
        } else {
            a->scene = (LcScene){0};
        }
        falls_publish(a);
    } else if (a->screen == COUNTDOWN) {
        a->prep.overlay.count = 0;
        if (a->prep.presentationActive) {
            a->scene = (LcScene){0};
            draw_presentation_with_falls(&item->game->cinematic, a->prep.presentation, &a->prep.context,
                                         &a->prep.presentationTime, &a->scene, &a->prep.overlay,
                                         fall_motion(a));
            falls_publish(a);
        } else {
            draw_round(a);
        }
    }
}

// Fieldwork retains sprite sheets for the renderer session. Six palettes
// share the Classic wallpaper. Load Midas and Outrun only on first use.
static const fw_sprite_atlas_t *menu_sheet(fw_game_t *g, bool playing) {
    static const char *const files[] = {
        "assets/menu/classic.atlas", "assets/menu/midas.atlas", "assets/menu/outrun.atlas",
        "assets/menu/classic_controls.atlas", "assets/menu/midas_controls.atlas"};
    App *a = g->state;
    _Static_assert(ARRAY(files) == ARRAY(a->menuSheets), "one cache entry per UI sheet");
    int theme = a->profile.theme;
    unsigned slot = theme == 3 ? 1 : theme == 6 ? 2 : 0;
    // A still-bound menu already contains the controls. If a tutorial took
    // its place, the HUD only needs the buttons and lettering, not the wall.
    if (playing && (!a->boundAtlas || a->boundAtlas != a->menuSheets[slot])) {
        if (theme == 2) slot = 3;
        if (theme == 3) slot = 4;
    }
    if (!(a->menuSheetsTried & (1u << slot))) {
        a->menuSheetsTried |= 1u << slot;
        a->menuSheets[slot] = fw_renderer_load_sprite_atlas(g->renderer, files[slot], 1, 1);
        if (!a->menuSheets[slot]) {
            fprintf(stderr, "Menu artwork unavailable at %s. %s\n", files[slot], SDL_GetError());
        }
    }
    return a->menuSheets[slot];
}

void preparation_atlas(fw_game_t *g) {
    App *a = g->state;
    Item *i = current(a);
    bool presentation = (a->screen == HOW || a->screen == COUNTDOWN) && !in_playground(a);
    bool play = a->screen == LIVE || a->screen == PLAYBACK || a->screen == PAUSED;
    bool board = play && a->scene.canvas.images;
    // Rebinding a linear sheet can decode and upload it again under HDR.
    // Only the two gold HUDs use menu artwork during ordinary play.
    if (play && !board && a->profile.theme != 2 && a->profile.theme != 3) {
        return;
    }
    const fw_sprite_atlas_t *guide = NULL;
    if ((presentation || board) && i && i->imageCount) {
        if (!i->pregameAtlas) {
            char path[768];
            SET(path, "%s/assets/tutorial.png", i->dir);
            i->pregameAtlas = fw_renderer_load_sprite_atlas(g->renderer, path, 1, 1);
        }
        guide = i->pregameAtlas;
    }
    const fw_sprite_atlas_t *atlas = guide ? guide : menu_sheet(g, play);
    if (atlas != a->boundAtlas && fw_renderer_set_ui_atlas(g->renderer, atlas)) {
        a->boundAtlas = atlas;
    }
    a->menuArt = !guide && atlas && a->boundAtlas == atlas;
}
void preparation_post(fw_game_t *g, const fw_view_t *v, fw_frame_overlay_t *out) {
    App *a = g->state;
    if (a->screen != HOW || in_playground(a) || current(a)->game->practice.mode == LC_NO_PRACTICE) {
        return;
    }
    PregameHost *p = &a->prep;
    if (!p->viewportShader) {
        p->viewportShader = fw_renderer_load_post_shader(g->renderer, "practice.frag", 16);
    }
    if (!p->viewportShader) {
        return;
    }
    p->sourceView = *v;
    preparation_surface(g);
    p->postUniforms[0] = (p->viewport.x * a->scale + a->xoff) / v->viewport.width;
    p->postUniforms[1] = (p->viewport.y * a->scale + a->yoff) / v->viewport.height;
    p->postUniforms[2] = p->viewport.w * a->scale / v->viewport.width;
    p->postUniforms[3] = p->viewport.h * a->scale / v->viewport.height;
    p->postPass = (fw_post_pass_t){p->viewportShader, p->postUniforms};
    out->post = (fw_post_chain_t){&p->postPass, 1};
}
fw_game_event_t preparation_pointer(const App *a, const fw_game_event_t *e) {
    fw_game_event_t mapped = *e;
    const LcRect *r = &a->prep.viewport;
    mapped.x = (e->x - a->xoff - r->x * a->scale) / (r->w * a->scale) * a->prep.sourceView.viewport.width;
    mapped.y = (e->y - a->yoff - r->y * a->scale) / (r->h * a->scale) * a->prep.sourceView.viewport.height;
    return mapped;
}
