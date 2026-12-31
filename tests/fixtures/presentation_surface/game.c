#include <licornus/game.h>
#undef NDEBUG /* Fixture checks also run in optimized SDK packages. */
#include <assert.h>
typedef struct {
    unsigned began, ended, final;
} Story;
typedef struct {
    unsigned ticks;
    float time;
} Practice;
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *action,
                                   LcSettings *out) {
    (void)c;
    if (action->id != 1) {
        return LC_REJECT_CHANGE;
    }
    out->round.value[0] = action->value;
    return LC_APPLY_CHANGE;
}
/* Same content in an embedded custom practice surface and a fullscreen intro. */
static void content(const LcPregameContext *c, LcScene *s, LcPresentationOverlay *o) {
    lc_camera(s, 0, 1, 4, 0, 0, .8f);
    lc_overlay_add(o, LC_OVERLAY_RECT, (LcRect){0, 0, 1, 1}, "")->color = 0x112233;
    const LcRect edge[] = {
        {-.1f, .05f, .2f, .1f}, {.9f, .05f, .2f, .1f}, {.4f, -.1f, .1f, .2f}, {.4f, .9f, .1f, .2f}};
    float w = .16f / c->surface.aspect;
    const LcRect picture[] = {
        {-w / 2, .3f, w, .16f}, {1 - w / 2, .3f, w, .16f}, {.6f, -.08f, w, .16f}, {.6f, .92f, w, .16f}};
    const LcRect words[] = {
        {-.03f, .7f, .3f, .2f}, {.97f, .7f, .3f, .2f}, {.15f, -.03f, .3f, .2f}, {.15f, .97f, .3f, .2f}};
    for (unsigned k = 0; k < 4; ++k) {
        lc_overlay_add(o, LC_OVERLAY_RECT, edge[k], "")->color = 0xfe4210 + k;
        lc_overlay_add(o, LC_OVERLAY_IMAGE, picture[k], "test")->opacity = 201.f / 255;
        LcOverlayItem *text = lc_overlay_add(o, LC_OVERLAY_TEXT, words[k], "MMMMMMMM");
        text->color = 0xa04010 + k;
        text->size = 80;
    }
    lc_overlay_add(o, LC_OVERLAY_RECT, (LcRect){-1, -1, .1f, .1f}, "")->color = 0x876543;
}
static void step(void *data, LcRound *r) {
    (void)data;
    (void)r;
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    (void)data;
    (void)r;
    lc_camera(s, 0, 1, 4, 0, 0, .8f);
}
static void practice_step(void *data, const LcPregameContext *c, const LcInput *in, float dt) {
    (void)c;
    (void)in;
    Practice *p = data;
    ++p->ticks;
    p->time += dt;
}
static void practice_draw(const void *data, const LcPregameContext *c, LcScene *s,
                          LcPresentationOverlay *o) {
    const Practice *p = data;
    content(c, s, o);
    lc_actor(s, 0, 0, 0, 0, 0, "idle", p->time);
    if (p->ticks >= 2) {
        lc_detach(s, 0, LC_RIGHT_ARM, (LcVec){4, 1, 0});
        lc_fall(s, 0, (LcVec){3, 0, 0});
    }
    LcCharacter body = lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL);
    LcRound frame = lc_pregame_round(c);
    lc_character_view(s, &body, 0, &frame, (LcCamera){.model = LC_CHASE});
}
static LcPregameTiming timing(const LcPregameContext *c) {
    return c->settings.round.value[0] ? lc_pregame_timing(.003f, .004f) : lc_pregame_timing(10, 0);
}
static void begin(void *data, const LcPregameContext *c, LcPrepPhase phase) {
    (void)c;
    Story *s = data;
    if (phase == LC_PREP_BRIEFING && (s->began & (1u << LC_PREP_CINEMATIC))) {
        assert(s->ended & (1u << LC_PREP_CINEMATIC));
    }
    s->began |= 1u << phase;
}
static void story_step(void *data, const LcPregameContext *c, const LcPresentationTime *t) {
    (void)c;
    Story *s = data;
    assert(t->elapsed >= 0 && t->elapsed <= t->duration);
    if (lc_presentation_crossed(t, t->duration)) {
        s->final |= 1u << t->phase;
    }
}
static void end(void *data, const LcPregameContext *c, LcPrepPhase phase, LcPresentationEnd why) {
    (void)c;
    Story *s = data;
    assert(s->began & (1u << phase));
    if (why == LC_COMPLETED) {
        assert(s->final & (1u << phase));
    }
    s->ended |= 1u << phase;
    if (phase == LC_PREP_BRIEFING) {
        puts("PASS short required briefing and terminal cue delivered");
    }
}
static void cinematic(const void *data, const LcPregameContext *c, const LcPresentationTime *t, LcScene *s,
                      LcPresentationOverlay *o) {
    (void)data;
    (void)t;
    content(c, s, o);
}
typedef struct { unsigned char value; } LiveState;
LC_GAME(.id = "presentation_surface", .state_size = sizeof(LiveState), .step = step, .draw = draw, .configure = configure,
        .practice = {.mode = LC_CUSTOM_PRACTICE,
                     .state_size = sizeof(Practice),
                     .step = practice_step,
                     .draw = practice_draw},
        .cinematic = {.policy = LC_FIRST_PER_SESSION,
                      .state_size = sizeof(Story),
                      .timing = timing,
                      .begin = begin,
                      .step = story_step,
                      .draw = cinematic,
                      .end = end},
        .badge = "", .description = "")
