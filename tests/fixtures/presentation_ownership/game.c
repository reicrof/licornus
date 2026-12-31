#include <licornus/game.h>
typedef struct { unsigned value; } LiveState;
#undef NDEBUG
#include <assert.h>

/* Toad's independent intro cast, Clue's opaque required reveal, and locked
 * OnePlane/Pebble settings, using only the public SDK. Deliberately distinctive
 * allocation sizes allow the external test shim to fail only these instances. */
typedef struct {
    unsigned magic;
} Exercise;
typedef struct {
    LcCharacter actor[5];
    unsigned begun, ended, steps;
} Story;
static void settings(const LcPregameContext *c, LcSettings *out) {
    if (!c->settings.round.revision) {
        out->round.value[0] = 1;
    }
}
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *a, LcSettings *out) {
    (void)c;
    if (a->id < 1 || a->id > 3) {
        return LC_REJECT_CHANGE;
    }
    out->round.value[a->id - 1] = a->value;
    return a->id == 2 ? LC_RESTART_PRACTICE : LC_APPLY_CHANGE;
}
static void bindings(const LcPregameContext *c, LcBindings *out) {
    if (!c->settings.round.value[2]) {
        lc_bind(out, "press", ACTION, LC_KEY_MOUSE_LEFT, LC_KEY_SPACE);
    }
}
static void tutorial(const LcPregameContext *c, LcTutorial *out) {
    (void)c;
    *out = (LcTutorial){0};
    snprintf(out->objective, sizeof out->objective, "Ownership");
    LcGuideBlock *b = lc_guide_add(out, LC_GUIDE_NUMBER, "Locked number");
    b->id = 10;
    b->value = 42;
    b->minimum = 0;
    b->maximum = 100;
    b->increment = 1;
    b->disabled = true;
    b = lc_guide_add(out, LC_GUIDE_CHOICE, "Locked choice");
    b->id = 11;
    b->selected = b->disabled = true;
}
static void exercise_begin(void *data, const LcPregameContext *c) {
    (void)c;
    Exercise *e = data;
    assert(e && !e->magic);
    e->magic = 0x1234;
}
static void exercise_end(void *data, const LcPregameContext *c) {
    (void)c;
    Exercise *e = data;
    assert(e && e->magic == 0x1234);
    e->magic = 0;
}
static void exercise_step(void *data, const LcPregameContext *c, const LcInput *input, float dt) {
    (void)c;
    (void)input;
    (void)dt;
    assert(data && ((Exercise *)data)->magic == 0x1234);
}
static void exercise_draw(const void *data, const LcPregameContext *c, LcScene *s,
                          LcPresentationOverlay *o) {
    (void)c;
    (void)o;
    assert(data && ((const Exercise *)data)->magic == 0x1234);
    lc_camera(s, 0, 2, 6, 0, -.15f, .8f);
    lc_floor(s, 30);
    for (unsigned i = 0; i < 5; ++i) {
        lc_actor(s, i, (float)i - 2, 0, 0, 0, "idle", 0);
    }
}
static bool ready(const LcPregameContext *c, const void *data, char *reason, size_t n) {
    (void)c;
    (void)reason;
    (void)n;
    assert(data && ((const Exercise *)data)->magic == 0x1234);
    return true;
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *s = &context->settings;
    (void)s;
    assert(r->count == 2);
    ((LiveState *)data)->value = 0x5678;
}
static void step(void *data, LcRound *r) { assert(((LiveState *)data)->value == 0x5678 && r->count == 2); }
static void draw(const void *data, const LcRound *r, LcScene *s) {
    assert(((const LiveState *)data)->value == 0x5678 && r->count == 2);
    lc_camera(s, 0, 2, 6, 0, -.15f, .8f);
    lc_floor(s, 30);
    for (unsigned i = 0; i < r->count; ++i) {
        lc_actor(s, i, (float)i - 1, 0, 0, 0, "idle", r->time);
    }
    s->minimalHud = true;
}
static LcPregameTiming timing(const LcPregameContext *c) {
    return lc_pregame_timing(1, c->settings.round.value[0]);
}
static void begin(void *data, const LcPregameContext *c, LcPrepPhase phase) {
    assert(c->count == 2 && c->round_info.count == 2);
    Story *s = data;
    assert(s && !(s->begun & (1u << phase)));
    if (phase == LC_PREP_BRIEFING && (s->begun & (1u << LC_PREP_CINEMATIC))) {
        assert(s->ended & (1u << LC_PREP_CINEMATIC));
    }
    s->begun |= 1u << phase;
    s->steps = 0;
    for (unsigned i = 0; i < 5; ++i) {
        s->actor[i] = lc_character_spawn((LcVec){(float)i - 2, 0, 0}, LC_CHARACTER_ALL);
    }
    lc_character_trip(&s->actor[4], 0);
}
static void story_step(void *data, const LcPregameContext *c, const LcPresentationTime *t) {
    Story *s = data;
    assert(s && (s->begun & (1u << t->phase)) && !(s->ended & (1u << t->phase)));
    LcRound r = lc_pregame_round(c);
    r.time = t->elapsed;
    r.dt = t->dt;
    LcIntent input = {0};
    lc_character_control(&s->actor[4], &r, 4, &input);
    ++s->steps;
}
static void story_draw(const void *data, const LcPregameContext *c, const LcPresentationTime *t,
                       LcScene *scene, LcPresentationOverlay *overlay) {
    const Story *s = data;
    assert(s && s->steps);
    LcRound r = lc_pregame_round(c);
    r.time = t->elapsed;
    lc_floor(scene, 30);
    for (unsigned i = 0; i < 5; ++i) {
        lc_character_draw(&s->actor[i], i, &r, scene);
    }
    lc_fall(scene, 4, (LcVec){3, 0, 0});
    lc_detach(scene, 4, LC_RIGHT_ARM, (LcVec){2, 1, 0});
    lc_mark(&scene->marks, 0, LC_BLOOD_POOL, (LcVec){1, 0, 0}, .2f, 0);
    lc_character_view(scene, &s->actor[4], 4, &r, (LcCamera){.model = LC_CHASE});
    scene->meter = s->actor[4].x;
    scene->minimalHud = true;
    if (t->phase == LC_PREP_BRIEFING) {
        lc_overlay_add(overlay, LC_OVERLAY_RECT, (LcRect){0, 0, 1, 1}, "")->color = 0x602080;
        lc_overlay_add(overlay, LC_OVERLAY_TEXT, (LcRect){.1f, .2f, .8f, .2f}, "Required role briefing");
    }
}
static void end(void *data, const LcPregameContext *c, LcPrepPhase phase, LcPresentationEnd why) {
    (void)c;
    Story *s = data;
    assert(s && (s->begun & (1u << phase)) && !(s->ended & (1u << phase)));
    s->ended |= 1u << phase;
    printf("PASS presentation end phase=%u reason=%u\n", phase, why);
}
LC_GAME(.id = "presentation_ownership", .state_size = sizeof(LiveState), .actor_capacity = 5,
        .initialize = initialize, .step = step, .draw = draw, .tutorial = tutorial, .settings = settings,
        .configure = configure, .bindings = bindings, .ready = ready,
        .practice = {.mode = LC_CUSTOM_PRACTICE,
                     .state_size = 65537,
                     .begin = exercise_begin,
                     .step = exercise_step,
                     .draw = exercise_draw,
                     .end = exercise_end},
        .cinematic = {.policy = LC_FIRST_PER_SESSION,
                      .state_size = 65539,
                      .timing = timing,
                      .begin = begin,
                      .step = story_step,
                      .draw = story_draw,
                      .end = end},
        .badge = "", .description = "")
