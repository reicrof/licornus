#include <licornus/game.h>
typedef struct { float value; } LiveState;
#undef NDEBUG /* Fixture checks also run in optimized SDK packages. */
#include <assert.h>
/* Preparation readiness also works when there is no practice state. */
static bool ready(const LcPregameContext *c, const void *practice, char *reason, size_t size) {
    if (!practice && c->settings.round.value[0] == 1) {
        return true;
    }
    snprintf(reason, size, "Choose a route before starting");
    return false;
}
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *action,
                                   LcSettings *draft) {
    (void)c;
    if (action->id != 1 || action->value != 1) {
        return LC_REJECT_CHANGE;
    }
    draft->round.value[0] = 1;
    return LC_APPLY_CHANGE;
}
static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    assert(!r->practice && settings->round.value[0] == 1);
    ((LiveState *)state)->value = settings->round.value[0];
}
static void step(void *state, LcRound *r) {
    (void)state;
    lc_win(r, 0);
}
static void draw(const void *state, const LcRound *r, LcScene *scene) {
    assert(!r->practice);
    lc_camera(scene, 320 + ((const LiveState *)state)->value, 2, 5, 0, -.2f, .8f);
}
LC_GAME(.id = "ready_only", .state_size = sizeof(LiveState), .step = step, .draw = draw,
        .initialize = initialize, .configure = configure, .ready = ready,
        .practice = {.mode = LC_NO_PRACTICE}, .badge = "", .description = "")
