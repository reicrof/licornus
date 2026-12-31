#include <licornus/game.h>
#undef NDEBUG
#include <assert.h>
#ifndef TEST_MOUSE
#define TEST_MOUSE 0
#endif
/* Ordinary practice must retain solver-owned visuals across render-only draws. */
static void settings(const LcPregameContext *c, LcSettings *out) {
    (void)c;
    out->round.value[0] = TEST_MOUSE;
}
static void bindings(const LcPregameContext *c, LcBindings *out) {
    if (c->settings.round.value[0]) {
        lc_bind(out, "recall", RECALL, LC_KEY_MOUSE_RIGHT, 0);
    } else {
        lc_bind(out, "move", LEFT, 'A', 0);
    }
}
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *action,
                                   LcSettings *out) {
    (void)c;
    if (action->id != 1 || (action->value != 0 && action->value != 1)) {
        return LC_REJECT_CHANGE;
    }
    out->round.value[0] = action->value;
    return LC_APPLY_CHANGE;
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)r;
    (void)settings;
    *(unsigned char *)data = 1;
}
static void step(void *data, LcRound *r) {
    assert(*(const unsigned char *)data == 1);
    (void)r;
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    assert(*(const unsigned char *)data == 1);
    lc_camera(s, 0, 1.1f, 4, 0, 0, .8f);
    lc_floor(s, 30);
    lc_actor(s, 0, 0, 0, 0, 0, "idle", r->time);
    lc_mark(&s->marks, 0, LC_BLOOD_POOL, (LcVec){1, 0, 0}, .2f, 0);
    if (r->tick >= 2) {
        lc_detach(s, 0, LC_RIGHT_ARM, (LcVec){4, 1, 0});
    }
    if (r->pointer.x > .5f) {
        lc_fragment(s, 0, LC_HEAD, (LcVec){-1, .5f, 0}, 0, 0);
    }
    lc_reticle(s, r->pointer.x, r->pointer.y);
}
typedef struct { unsigned char value; } LiveState;
LC_GAME(.id = "practice_physics", .state_size = sizeof(LiveState), .initialize = initialize, .step = step, .draw = draw,
        .settings = settings, .configure = configure, .bindings = bindings,
        .practice = {.mode = LC_GAME_PRACTICE}, .badge = "", .description = "")
