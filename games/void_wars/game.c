#define LC_WITH_VOID_WARS
#include <licornus/game.h>

static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    (void)context;
    start_sector(data, r, 0, false);
}
LC_GAME(.id = "void_wars", .state_size = sizeof(Sector), .initialize = initialize, .step = step,
        .draw = draw, .bindings = bindings, .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Star ace",
        .description = "Destroy two bases or four enemy ships.")
