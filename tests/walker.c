#include <licornus/game.h>
typedef struct {
    LcCharacter player[2];
} Walker;
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    Walker *game = data;
    for (unsigned i = 0; i < 2; ++i) {
        game->player[i] = lc_character_spawn((LcVec){0, 0, -2.f * i}, r->capabilities);
    }
}
static void step(void *data, LcRound *r) {
    Walker *game = data;
    LcRoster team = {.input = {lc_character_input(r)}};
    for (unsigned i = 0; i < 2; i++) {
        LcCharacter *p = team.body[i] = game->player + i;
        if (r->hit.valid && r->hit.player == i) {
            lc_character_trip(p, r->time);
        }
    }
    lc_characters_step(&team, r);
    if (r->tick == 5) {
        lc_win(r, 0);
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Walker *game = data;
    for (unsigned i = 0; i < 2; i++) {
        lc_character_draw(&game->player[i], i, r, s);
    }
#ifdef LC_QUERY_MISSING
    // Deliberately repeat both bad queries across frames to test bounded diagnostics.
    if (r->tick >= 4) {
        lc_prop(s, "absent_part", 0, 0, 0, 0, 1, 0);
        lc_actor(s, 1, 0, 0, -2, 0, "absent_pose", 0);
    }
#endif
    lc_camera(s, 0, 1.05f, 4, 0, 0, .90f);
}
#ifdef LC_CUSTOM_BINDINGS
static void bindings(const LcPregameContext *c, LcBindings *out) {
    (void)c;
    lc_bind(out, "move", LEFT, 'A', 0);
}
#define WALKER_BINDINGS bindings
#else
#define WALKER_BINDINGS NULL
#endif
LC_GAME(.bindings = WALKER_BINDINGS, .initialize = initialize, .practice = {.mode = LC_GAME_PRACTICE},
        .id = "walker", .state_size = sizeof(Walker), .step = step, .draw = draw, .badge = "",
        .description = "")
