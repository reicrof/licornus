#include <licornus/game.h>
typedef struct {
    unsigned initialized;
} Game;
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    ((Game *)data)->initialized = lc_rand(r, 1000) + 1;
}
static void step(void *data, LcRound *r) {
    (void)data;
    if (r->pressed & ACTION) {
        lc_win(r, 0);
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    (void)r;
    lc_camera(s, 0, 2, 5, 0, -.2f, .8f);
    lc_heading(s, "Initialized %u", ((const Game *)data)->initialized);
}
LC_GAME(.id = "practice_cycle", .state_size = sizeof(Game), .initialize = initialize, .step = step,
        .draw = draw, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "", .description = "")
