#include "host.h"
#include <fieldwork/window.h>

/* Exercises packages through host entry points and real game callbacks. Never
 * patches fixture state, schedule age, RNG or input bits to manufacture success. */
#define CHECK(condition, message)                                                                          \
    do {                                                                                                   \
        if (!(condition)) {                                                                                \
            fprintf(stderr, "FAIL pregame case %d: %s (%s)\n", a->script, message, a->notice);             \
            fw_game_exit(g, 1);                                                                            \
            return;                                                                                        \
        }                                                                                                  \
    } while (0)
static void key(fw_game_t *g, fw_game_key_t physical, int action, bool down) {
    input(g, &(fw_game_event_t){
                 .type = down ? FW_GAME_KEY_DOWN : FW_GAME_KEY_UP, .key = physical, .action = action});
}
static int fixture(App *a, const char *id) {
    for (int k = 0; k < a->total; ++k) {
        if (!strcmp(a->items[k].id, id)) {
            return k;
        }
    }
    return -1;
}
void pregame_cases(fw_game_t *g) {
    App *a = g->state;
    static unsigned sessionSeed, roundSeed, practiceTicks;
    static uint64_t roundId;
    static bool overlap;
    static void *practice;
    const char *checkPrefs = getenv("LC_PREF_CHECK");
    switch (a->script) {
    case 0: {
        int index = fixture(a, "preparation_fixture");
        CHECK(index >= 0, "fixture installed");
        a->bots = 3;
        start(g, index);
        CHECK(a->screen == HOW && a->prep.configured, "tutorial opened");
        if (checkPrefs) {
            CHECK(a->prep.context.settings.local.value[0] == 1.75f &&
                      a->prep.context.settings.local.value[1] == -25,
                  "Dance preferences persisted");
            puts("PASS Dance preferences reloaded in a new process");
            fw_game_exit(g, 0);
            return;
        }
        CHECK(a->prep.context.settings.local.value[0] == 1, "preference defaults");
        sessionSeed = a->seed;
        roundSeed = a->prep.context.seed;
        roundId = a->prep.context.round;
        break;
    }
    case 1: {
        practice = a->prep.practiceState;
        practiceTicks = a->prep.practiceTick;
        preparation_action(g, 10, 1.75f);
        preparation_action(g, 11, -25);
        CHECK(a->prep.practiceState == practice && a->prep.practiceTick == practiceTicks,
              "Dance adjustment keeps exercise running");
        unsigned revision = a->prep.context.settings.local.revision;
        preparation_action(g, 10, 1.75f);
        preparation_action(g, 10, 5);
        CHECK(a->prep.context.settings.local.revision == revision, "unchanged/invalid actions ignored");
        preparation_action(g, 7, 4);
        preparation_roster(g, 4);
        CHECK(a->prep.context.settings.round.value[0] == 4 && a->prep.context.count == 5,
              "valid choices survive roster edits");
        preparation_roster(g, 2);
        CHECK(a->prep.context.settings.round.value[0] == 3, "game reconciles invalid roster choices");
        CHECK(a->prep.context.seed == roundSeed && a->prep.context.round == roundId &&
                  a->seed == sessionSeed,
              "roster edits preserve pending round identity and RNG");
        break;
    }
    case 2:
        preparation_focus(a, true);
        key(g, FW_KEY_RETURN, -1, true);
        CHECK(a->screen == HOW && (a->round.pressed & ACTION), "Pachi Enter routed to practice action");
        preparation_practice(g);
        CHECK(strstr(a->scene.hud, "sends 1"), "Pachi practice received Enter");
        key(g, FW_KEY_SPACE, 0, true);
        controls_consume(a);
        key(g, FW_KEY_RETURN, -1, false);
        CHECK((a->round.held & ACTION) && !a->round.released, "alternate key keeps action held");
        key(g, FW_KEY_SPACE, 0, false);
        CHECK(!(a->round.held & ACTION) && (a->round.released & ACTION), "last release ends action");
        break;
    case 3:
        input(g, &(fw_game_event_t){.type = FW_GAME_POINTER_MOVE, .dx = 50});
        preparation_practice(g);
        CHECK(strstr(a->scene.hud, "dx 0.250"), "relative motion arrives once");
        preparation_practice(g);
        CHECK(strstr(a->scene.hud, "dx 0.000 total 0.250"), "relative motion consumed");
        preparation_focus(a, false);
        CHECK(!a->round.held && !a->round.aimX, "focus loss clears input");
        if (!a->headless) {
            CHECK(fw_window_set_mode(g->window, (fw_window_size_t){1024, 768}, false), "resize 4:3");
        }
        break;
    case 4: {
        LcSurface surface = a->prep.context.surface;
        CHECK(fabsf(a->prep.viewport.w / a->prep.viewport.h - surface.aspect) < .001f,
              "surface matches viewport");
        CHECK(fabsf(a->scene.reticleX / surface.width - 1) < .001f &&
                  fabsf(a->scene.reticleY / surface.height - 1) < .001f,
              "draw sees actual surface size");
        if (!a->headless) {
            CHECK(fabsf(surface.aspect - 4.f / 3) < .001f, "4:3 context updated on resize");
            CHECK(fw_window_set_mode(g->window, (fw_window_size_t){1680, 720}, false), "resize ultrawide");
        }
        break;
    }
    case 5:
        if (!a->headless) {
            CHECK(fabsf(a->prep.context.surface.aspect - 7.f / 3) < .001f, "ultrawide context");
        }
        preparation_action(g, 9, 1);
        preparation_focus(a, true);
        CHECK(a->gameBindings.count == 12, "One Plane declares twelve actions");
        for (unsigned k = 0; k < 12; ++k) {
            const LcAction *action = &a->gameBindings.actions[k];
            fw_game_key_t physical = (fw_game_key_t)(SDL_SCANCODE_A + action->keys[0] - 'A');
            char token[40], prompt[128];
            SET(token, "{%s}", action->id);
            CHECK(control_prompt(a, token, prompt, sizeof prompt) && prompt[0] == (char)action->keys[0] &&
                      !prompt[1],
                  "One Plane chart matches effective binding");
            key(g, physical, -1, true);
            CHECK(a->round.pressed == action->bit && a->round.held == action->bit,
                  "semantic flight action");
            key(g, physical, -1, false);
            CHECK(!a->round.held && a->round.released == action->bit, "semantic flight release");
            controls_consume(a);
        }
        {
            LcPregameContext another = a->prep.context;
            another.local = 1;
            LcBindings bindings = {0};
            current(a)->game->bindings(&another, &bindings);
            CHECK(prep_bindings_valid(&bindings) && memcmp(&bindings, &a->gameBindings, sizeof bindings),
                  "per-player layouts remain independent");
        }
        break;
    case 6:
        preparation_start(g);
        CHECK(a->screen == COUNTDOWN && !a->intro && !a->round.tick && !a->round.time,
              "no-intro countdown gates gameplay");
        CHECK(a->scene.eye.x == 103 && strstr(a->scene.hud, "speed 1.75"), "fresh initialized live scene");
        CHECK(a->seed == sessionSeed, "configuration/practice did not consume session RNG");
        break;
    case 7:
        if (a->screen == COUNTDOWN) {
            return;
        }
        CHECK(a->screen == LIVE && !a->round.tick, "countdown has not simulated gameplay");
        for (unsigned k = 0; k < a->gameBindings.count; ++k) {
            const LcAction *action = &a->gameBindings.actions[k];
            fw_game_key_t physical = (fw_game_key_t)(SDL_SCANCODE_A + action->keys[0] - 'A');
            key(g, physical, -1, true);
            CHECK(a->round.pressed == action->bit && a->round.held == action->bit,
                  "all live actions take precedence over optional HUD shortcuts");
            key(g, physical, -1, false);
            controls_consume(a);
        }
        key(g, (fw_game_key_t)(SDL_SCANCODE_A + a->gameBindings.actions[0].keys[0] - 'A'), -1, true);
        break;
    case 8:
        CHECK(strstr(a->scene.hud, "sends 1"), "same flight bindings work live");
        start(g, a->current);
        break;
    case 9:
        preparation_start(g);
        CHECK(!a->intro, "repeat omits cinematic and retains required briefing");
        break;
    case 10:
        if (a->screen == COUNTDOWN) {
            return;
        }
        CHECK(a->screen == LIVE, "repeat reached play");
        key(g, FW_KEY_RETURN, -1, true);
        break;
    case 11:
        CHECK(strstr(a->scene.hud, "sends 1"), "Pachi Enter works during live gameplay");
        leave(g);
        start(g, fixture(a, "preparation_fixture"));
        preparation_action(g, 9, 3);
        break;
    case 12:
        preparation_start(g);
        CHECK(a->intro && a->prep.flow.countdown_start == 7 && a->prep.flow.go_at == 10,
              "Clockwork full schedule");
        break;
    case 13:
        overlap |= a->intro && a->prep.flow.age >= 7;
        if (a->screen == COUNTDOWN) {
            return;
        }
        CHECK(overlap && a->screen == LIVE && !a->round.tick, "Clockwork countdown overlaps cinematic");
        start(g, a->current);
        preparation_action(g, 9, 3);
        break;
    case 14:
        preparation_start(g);
        CHECK(!a->intro && a->prep.flow.go_at == 3, "Clockwork repeat uses ordinary countdown");
        leave(g);
        start(g, fixture(a, "preparation_fixture"));
        preparation_action(g, 9, 3);
        break;
    case 15:
        preparation_start(g);
        CHECK(a->intro, "fresh session restores cinematic");
        break;
    case 16:
        preparation_vote(g);
        CHECK(!a->intro && a->prep.flow.skipped && fabs(a->prep.flow.go_at - a->prep.flow.age - 3) < .001,
              "Clockwork majority skip schedule");
        leave(g);
        start(g, fixture(a, "practice_cycle"));
        sessionSeed = a->seed;
        preparation_focus(a, true);
        key(g, FW_KEY_SPACE, 0, true);
        break;
    case 17:
        CHECK(a->round.winner == 0, "game practice reached actual result");
        key(g, FW_KEY_SPACE, 0, false);
        break;
    case 18:
        if (a->round.winner != -1) {
            return;
        }
        CHECK(a->seed == sessionSeed && a->screen == HOW && !a->best.frames,
              "automatic practice restart leaves session RNG and highlights untouched");
        puts("PASS One Plane, PachiPachi, Dance, Clockwork, initialized countdown, viewport and RNG cases");
        fw_game_exit(g, 0);
        return;
    default:
        CHECK(false, "unknown test stage");
    }
    ++a->script;
}
