#include "host.h"
#include <fieldwork/window.h>

/* Exercise host entry points and public fixture callbacks, including the final UI. */
#define REQUIRE(test, message)                                                                             \
    do {                                                                                                   \
        if (!(test)) {                                                                                     \
            fprintf(stderr, "FAIL shared input case %d: %s (%s)\n", a->script, message, a->notice);        \
            fw_game_exit(g, 1);                                                                            \
            return;                                                                                        \
        }                                                                                                  \
    } while (0)
static unsigned rendered;
static int find_fixture(App *a, const char *id) {
    for (int k = 0; k < a->total; k++) {
        if (!strcmp(a->items[k].id, id)) {
            return k;
        }
    }
    return -1;
}
static void key(fw_game_t *g, fw_game_key_t physical, bool down) {
    input(g, &(fw_game_event_t){
                 .type = down ? FW_GAME_KEY_DOWN : FW_GAME_KEY_UP, .key = physical, .action = -1});
}
static void pointer(fw_game_t *g, float x, float y, float dx, float dy, bool wheel) {
    App *a = g->state;
    float width = a->prep.sourceView.viewport.width, height = a->prep.sourceView.viewport.height;
    if (a->screen == HOW) {
        LcRect v = a->prep.viewport;
        x = a->xoff + (v.x + x * v.w) * a->scale;
        y = a->yoff + (v.y + y * v.h) * a->scale;
    } else {
        x *= width;
        y *= height;
    }
    input(g, &(fw_game_event_t){.type = wheel ? FW_GAME_POINTER_WHEEL : FW_GAME_POINTER_MOVE,
                                .x = x,
                                .y = y,
                                .dx = dx,
                                .dy = dy,
                                .action = -1});
}
static bool bindings(fw_game_t *g) {
    App *a = g->state;
    const fw_game_key_t keys[] = {FW_KEY_F1,
                                  FW_KEY_F2,
                                  SDL_SCANCODE_F3,
                                  FW_KEY_TAB,
                                  SDL_SCANCODE_LEFTBRACKET,
                                  SDL_SCANCODE_RIGHTBRACKET};
    for (unsigned k = 0; k < ARRAY(keys); k++) {
        controls_consume(a);
        key(g, keys[k], true);
        unsigned bit = 1u << (12 + k);
        if (a->round.pressed != bit || a->round.held != bit) {
            return false;
        }
        key(g, keys[k], false);
        if (a->round.held || a->round.released != bit) {
            return false;
        }
    }
    const fw_game_key_t mods[][2] = {{SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT},
                                     {SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL},
                                     {SDL_SCANCODE_LALT, SDL_SCANCODE_RALT}};
    const unsigned bits[] = {SPRINT, GUARD, RECALL};
    for (unsigned k = 0; k < ARRAY(mods); k++) {
        controls_consume(a);
        key(g, mods[k][1], true);
        if (a->round.pressed != bits[k]) {
            return false;
        }
        controls_consume(a);
        key(g, mods[k][0], true);
        if (a->round.pressed || a->round.held != bits[k]) {
            return false;
        }
        key(g, mods[k][1], false);
        if (a->round.released || a->round.held != bits[k]) {
            return false;
        }
        key(g, mods[k][0], false);
        if (a->round.held || a->round.released != bits[k]) {
            return false;
        }
    }
    controls_consume(a);
    return true;
}
static bool click_region(fw_game_t *g, float worldX, bool expected) {
    App *a = g->state;
    fw_view_t v = fw_game_play_view(g, fw_game_alpha(g));
    fw_vec3_t pixel;
    if (!fw_view_project(&v, fw_vec3(worldX, 0, 0), &pixel)) {
        return false;
    }
    controls_consume(a);
    fw_game_event_t e = {
        .type = FW_GAME_POINTER_MOVE, .x = pixel.x, .y = pixel.y, .action = KEY_PRIMARY, .button = 1};
    input(g, &e);
    e.type = FW_GAME_POINTER_DOWN;
    input(g, &e);
    bool ok = !!(a->round.pressed & ACTION) == expected;
    key(g, FW_KEY_SPACE, true);
    ok &= (a->round.held & ACTION) != 0;
    controls_consume(a);
    key(g, FW_KEY_SPACE, false);
    ok &= !!(a->round.held & ACTION) == expected;
    ok &= !!(a->round.released & ACTION) == !expected;
    controls_consume(a);
    restore_controls(g);
    ok &= !!(a->round.held & ACTION) == expected;
    e.type = FW_GAME_POINTER_UP;
    input(g, &e);
    controls_consume(a);
    return ok && !a->round.held;
}
static bool inject_primary(fw_game_t *g, float worldX, fw_input_kind_t kind) {
    fw_view_t view = fw_game_play_view(g, fw_game_alpha(g));
    fw_vec3_t pixel;
    return fw_view_project(&view, fw_vec3(worldX, 0, 0), &pixel) &&
           fw_game_inject_input(
               g, (fw_game_input_t){.kind = kind, .key = FW_MOUSE_LEFT, .x = pixel.x, .y = pixel.y});
}
void input_cases(fw_game_t *g) {
    App *a = g->state;
    static float exercise;
    switch (a->script) {
    case 0: {
        a->profile.theme = getenv("LC_TEST_MIDAS") ? 3 : 0;
        a->bots = 3;
        int i = find_fixture(a, "preparation_fixture");
        REQUIRE(i >= 0, "fixture installed");
        start(g, i);
        preparation_start(g);
        REQUIRE(a->screen == HOW && strstr(a->notice, "Preparing"),
                "readiness preserves unprepared tutorial");
        preparation_action(g, 9, 4);
        break;
    }
    case 1: {
        REQUIRE(a->scene.meter == 0 && !a->round.inputActive, "Dance exercise waits for focus");
        preparation_focus(a, true);
        pointer(g, .25f, .75f, 8, -4, false);
        pointer(g, .25f, .75f, 0, 2, true);
        preparation_practice(g);
        REQUIRE(fabsf(a->scene.reticleX - .25f) < .001f && fabsf(a->scene.reticleY - .75f) < .001f,
                "practice pointer normalized to its surface");
        REQUIRE(strstr(a->scene.detail, "active 1 inside 1 dx 8.0 dy -4.0 wheel 2.0"),
                "practice pointer snapshot");
        preparation_practice(g);
        REQUIRE(strstr(a->scene.detail, "dx 0.0 dy 0.0 wheel 0.0"), "pointer transients consumed once");
        REQUIRE(bindings(g) && a->prep.focused,
                "Frontline votes, Ultimatron spectators and either-side modifiers in practice");
        exercise = a->scene.meter;
        preparation_focus(a, false);
        break;
    }
    case 2: {
        REQUIRE(a->scene.meter == exercise && strstr(a->scene.detail, "active 0"),
                "unfocused exercise stays paused");
        void *state = a->prep.practiceState;
        preparation_action(g, 10, 1.25f);
        REQUIRE(a->prep.practiceState == state && a->scene.meter == exercise,
                "calibration preserves paused exercise");
        preparation_focus(a, true);
        key(g, FW_KEY_ESCAPE, true);
        REQUIRE(!a->prep.focused && !a->round.inputActive, "Escape releases bound practice");
        preparation_focus(a, true);
        input(g, &(fw_game_event_t){.type = FW_GAME_FOCUS_LOST});
        REQUIRE(!a->round.inputActive && !a->round.held && !a->round.pointer.wheel,
                "focus loss clears gameplay input");
        preparation_focus(a, true);
        if (!a->headless) {
            input(g, &(fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                                        .button = 1,
                                        .x = a->xoff + 45 * a->scale,
                                        .y = a->yoff + 170 * a->scale});
            REQUIRE(!a->prep.focused, "clicking outside practice releases it");
            input(g, &(fw_game_event_t){.type = FW_GAME_POINTER_UP,
                                        .button = 1,
                                        .x = a->xoff + 45 * a->scale,
                                        .y = a->yoff + 170 * a->scale});
            preparation_focus(a, true);
        }
        preparation_practice(g);
        REQUIRE(a->scene.meter > exercise && strstr(a->scene.detail, "active 1"),
                "exercise resumes after recapture");
        preparation_start(g);
        REQUIRE(a->screen == COUNTDOWN, "custom practice readiness allows start");
        break;
    }
    case 3:
        if (a->screen == COUNTDOWN) {
            return;
        }
        REQUIRE(a->screen == LIVE && a->round.inputActive, "live owns input");
        break;
    case 4:
        pointer(g, .25f, .75f, 8, -4, false);
        pointer(g, .25f, .75f, 0, 2, true);
        sample_round(a);
        REQUIRE(fabsf(a->scene.reticleX - .25f) < .001f && fabsf(a->scene.reticleY - .75f) < .001f,
                "live pointer equals practice coordinates");
        REQUIRE(strstr(a->scene.detail, "active 1 inside 1 dx 8.0 dy -4.0 wheel 2.0"),
                "PegMeMaybe live pointer and zoom");
        sample_round(a);
        REQUIRE(strstr(a->scene.detail, "dx 0.0 dy 0.0 wheel 0.0"), "live transients consumed once");
        REQUIRE(bindings(g), "same semantic bindings work live");
        if (!a->headless) {
            REQUIRE(click_region(g, 0, true), "custom primary hits declared region");
            REQUIRE(click_region(g, 2.5f, false), "custom primary respects click region");
        }
        break;
    case 5: {
        leave(g);
        start(g, find_fixture(a, "ready_only"));
        preparation_start(g);
        REQUIRE(a->screen == HOW && strstr(a->notice, "Choose a route"),
                "no-practice readiness rejects incomplete settings");
        preparation_action(g, 1, 1);
        preparation_start(g);
        REQUIRE(a->screen == COUNTDOWN && a->scene.eye.x == 321,
                "no-practice readiness accepts configured round");
        leave(g);
        start(g, find_fixture(a, "preparation_fixture"));
        preparation_focus(a, true);
        key(g, FW_KEY_TAB, true);
        REQUIRE(!a->prep.focused, "unbound Tab returns to tutorial");
        preparation_action(g, 9, 3);
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1024, 768}, false), "4:3 resize");
        }
        break;
    }
    case 6:
        preparation_start(g);
        REQUIRE(a->intro, "full Clockwork cinematic");
        break;
    case 7:
        if (a->prep.flow.age < 7.2) {
            return;
        }
        REQUIRE(a->intro && a->prep.flow.age >= a->prep.flow.countdown_start,
                "countdown overlaps cinematic");
        break;
    case 8:
        if (!a->headless && !(rendered & 1)) {
            return;
        }
        preparation_vote(g);
        REQUIRE(a->prep.flow.skipped && !a->intro, "skip transitions to ordinary countdown");
        break;
    case 9:
        if (!a->headless && !(rendered & 2)) {
            return;
        }
        leave(g);
        start(g, find_fixture(a, "preparation_fixture"));
        preparation_action(g, 9, 3);
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1680, 720}, false),
                    "ultrawide resize");
        }
        break;
    case 10:
        preparation_start(g);
        break;
    case 11:
        if (a->prep.flow.age < 7.2) {
            return;
        }
        REQUIRE(a->intro, "ultrawide full cinematic");
        break;
    case 12:
        if (!a->headless && !(rendered & 4)) {
            return;
        }
        preparation_vote(g);
        break;
    case 13:
        if (!a->headless && !(rendered & 8)) {
            return;
        }
        leave(g);
        start(g, find_fixture(a, "practice_cycle"));
        break;
    case 14:
        REQUIRE(!a->round.tick && !a->round.inputActive, "ordinary practice waits for focus");
        preparation_focus(a, true);
        break;
    case 15:
        REQUIRE(a->round.tick > 0, "ordinary practice runs when focused");
        exercise = a->round.tick;
        preparation_focus(a, false);
        break;
    case 16:
        REQUIRE(a->round.tick == exercise, "ordinary practice pauses while unfocused");
        preparation_focus(a, true);
        preparation_practice(g);
        REQUIRE(a->round.tick == exercise + 1, "ordinary practice resumes its existing state");
        if (a->headless) {
            goto finished;
        }
        leave(g);
        start(g, find_fixture(a, "preparation_fixture"));
        preparation_action(g, 9, 5);
        break;
    case 17:
        preparation_start(g);
        REQUIRE(!a->gameBindings.count, "empty custom map selects the profile");
        break;
    case 18:
        if (a->screen != LIVE) {
            return;
        }
        REQUIRE(inject_primary(g, 2.5f, FW_INPUT_DOWN), "inject rejected primary");
        break;
    case 19:
        REQUIRE(!a->round.held && !a->round.pressed, "profile primary miss rejected");
        REQUIRE(fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = FW_KEY_SPACE}),
                "inject alternative press");
        break;
    case 20:
        REQUIRE(a->round.held == ACTION && a->round.pressed == ACTION, "profile alternative starts action");
        REQUIRE(fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = FW_KEY_SPACE}),
                "inject alternative release");
        break;
    case 21:
        REQUIRE(!a->round.held && a->round.released == ACTION,
                "rejected primary cannot retain profile hold");
        restore_controls(g);
        REQUIRE(!a->round.held, "rewind cannot restore a rejected profile primary");
        REQUIRE(inject_primary(g, 2.5f, FW_INPUT_UP), "release rejected primary");
        break;
    case 22:
        REQUIRE(inject_primary(g, 0, FW_INPUT_DOWN), "inject accepted primary");
        break;
    case 23:
        REQUIRE(a->round.held == ACTION && a->round.pressed == ACTION, "profile primary hit accepted");
        REQUIRE(fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_TAP, .key = FW_KEY_SPACE}),
                "tap alternative while primary stays held");
        break;
    case 24:
        REQUIRE(a->round.held == ACTION && !a->round.released && !a->round.pressed,
                "accepted primary retains action without duplicate edges");
        restore_controls(g);
        REQUIRE(a->round.held == ACTION, "rewind restores an accepted profile primary");
        REQUIRE(inject_primary(g, 0, FW_INPUT_UP), "release accepted primary");
        break;
    case 25:
        REQUIRE(!a->round.held && a->round.released == ACTION, "last accepted binding releases action");
        goto finished;
    default:
        REQUIRE(false, "unexpected stage");
    }
    ++a->script;
    return;
finished:
    puts("PASS shared input, focus, readiness, pointer parity and rendered countdown surfaces");
    fw_game_exit(g, 0);
}
/* Inspect final themed UI output. The fixture uses a unique full-surface color. */
bool input_cases_presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    unsigned bit = a->script == 8 ? 1 : a->script == 9 ? 2 : a->script == 12 ? 4 : a->script == 13 ? 8 : 0;
    if (!bit || (rendered & bit)) {
        return false;
    }
    bool cover = false, countdown = false, aligned = false, filled = false;
    fw_view_t view = fw_game_play_view(g, fw_game_alpha(g));
    fw_vec3_t point;
    bool projected = fw_view_project(&view, fw_vec3(1, 3, 0), &point);
    float scale = a->ui.scale, factor = a->scale / scale;
    for (unsigned k = 0; k < a->ui.count; k++) {
        const fw_ui_quad_t *q = a->ui.quads + k;
        if (q->color[0] == 0xcc && q->color[1] == 0x22 && q->color[2] == 0x77) {
            cover = fabsf(q->rect.x * scale) < 1 && fabsf(q->rect.y * scale) < 1 &&
                    fabsf(q->rect.w * scale - info.width) < 1 && fabsf(q->rect.h * scale - info.height) < 1;
        }
        if (q->color[0] == 0x22 && q->color[1] == 0xcc && q->color[2] == 0x77) {
            aligned = projected && fabsf((q->rect.x + q->rect.w / 2) * scale - point.x) < 1 &&
                      fabsf((q->rect.y + q->rect.h / 2) * scale - point.y) < 1;
        }
        // Check the foreground numeral, excluding its offset outline. Leave the
        // game visible behind the countdown in both full and skipped intros.
        float cx = ((q->rect.x + q->rect.w / 2) * scale - a->xoff) / a->scale;
        float cy = ((q->rect.y + q->rect.h / 2) * scale - a->yoff) / a->scale;
        if (fabsf(cx - 640) < 1 && fabsf(cy - 339) < 1) {
            countdown |= q->uv.x == 192 && q->uv.y >= FW_UI_ATLAS_H && q->uv.w == 192 && q->uv.h == 192 &&
                         q->color[3] == 255 && fabsf(q->rect.w - 128 * factor) < .1f &&
                         fabsf(q->rect.h - 128 * factor) < .1f;
            filled |= q->radius >= 70 * factor && q->color[3] > 160;
        }
    }
    if (!countdown || filled || ((bit & 5) && (!cover || !aligned))) {
        fprintf(stderr,
                "FAIL rendered pregame stage %d: countdown %d filled %d full cover %d alignment %d\n",
                a->script, countdown, filled, cover, aligned);
        fw_game_exit(g, 1);
        return false;
    }
    printf("PASS rendered %ux%u %s: countdown visible%s\n", info.width, info.height,
           a->profile.theme == 3 ? "Midas" : "base", (bit & 5) ? ", overlay fills surface" : " after Skip");
    rendered |= bit;
    return true;
}
