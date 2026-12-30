#include "host.h"
#include <fieldwork/window.h>

/* Public packages exercise the host, then inspect the actual submitted scene/UI. */
#define REQUIRE(test, message)                                                                             \
    do {                                                                                                   \
        if (!(test)) {                                                                                     \
            fprintf(stderr, "FAIL surface case %d: %s (%s)\n", a->script, message, a->notice);             \
            fw_game_exit(g, 1);                                                                            \
            return;                                                                                        \
        }                                                                                                  \
    } while (0)
static unsigned rendered, pausedTick;
static FallFrame pausedFrame;
static int fixture(App *a, const char *id) {
    for (int k = 0; k < a->total; ++k) {
        if (!strcmp(a->items[k].id, id)) {
            return k;
        }
    }
    return -1;
}
static void pointer(fw_game_t *g, float x, float y) {
    App *a = g->state;
    if (a->screen == HOW) {
        LcRect v = a->prep.viewport;
        x = a->xoff + (v.x + x * v.w) * a->scale;
        y = a->yoff + (v.y + y * v.h) * a->scale;
    } else {
        x *= a->prep.sourceView.viewport.width;
        y *= a->prep.sourceView.viewport.height;
    }
    input(g, &(fw_game_event_t){.type = FW_GAME_POINTER_MOVE, .x = x, .y = y, .action = -1});
}
static bool mouse_binding(fw_game_t *g) {
    App *a = g->state;
    preparation_focus(a, true);
    pointer(g, .5f, .5f);
    fw_game_event_t e = {
        .type = FW_GAME_POINTER_DOWN, .button = 3, .action = -1, .x = a->pointerX, .y = a->pointerY};
    input(g, &e);
    bool ok = a->round.held == RECALL && a->round.pressed == RECALL;
    e.type = FW_GAME_POINTER_UP;
    input(g, &e);
    return ok && !a->round.held && a->round.released == RECALL;
}
void surface_cases(fw_game_t *g) {
    App *a = g->state;
    REQUIRE(a->clock < 900, "bounded test progression");
    switch (a->script) {
    case 0: {
        a->profile.theme = getenv("LC_TEST_MIDAS") ? 3 : 0;
        a->bots = 1;
        const char *ids[] = {"surface_invalid", "surface_off", "surface_free", "practice_physics",
                             "presentation_surface"};
        for (unsigned k = 0; k < ARRAY(ids); ++k) {
            REQUIRE(fixture(a, ids[k]) >= 0, "fixtures installed");
        }
        start(g, fixture(a, ids[0]));
        REQUIRE(!a->prep.configured && strstr(a->notice, "reserved by drag-look"),
                "initial conflicting map rejected with useful diagnostic");
        preparation_focus(a, true);
        preparation_practice(g);
        preparation_draw(a);
        REQUIRE(!a->prep.focused && !a->round.inputActive && !a->scene.fragments,
                "rejected configuration cannot run or draw uninitialized practice");
        preparation_start(g);
        REQUIRE(a->screen == HOW, "invalid bindings cannot start");
        for (unsigned k = 1; k <= 2; ++k) {
            leave(g);
            start(g, fixture(a, ids[k]));
            REQUIRE(a->prep.configured && mouse_binding(g), "RMB action works with off/free look");
        }
        leave(g);
        start(g, fixture(a, "practice_physics"));
        REQUIRE(a->prep.configured, "drag-look keyboard action accepted");
        char prompt[128];
        control_prompt(a, "{move} / {right}", prompt, sizeof prompt);
        REQUIRE(!strcmp(prompt, "A / {right}") && !*action_hint(a, ACTION) &&
                    !strcmp(action_hint(a, LEFT), "A"),
                "custom hints never advertise inactive profile keys");
        preparation_focus(a, true);
        input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_A, .action = -1});
        LcSettings settings = a->prep.context.settings;
        LcBindings bindings = a->gameBindings;
        preparation_action(g, 1, 1);
        REQUIRE(strstr(a->notice, "reserved by drag-look") && a->round.held == LEFT &&
                    !memcmp(&settings, &a->prep.context.settings, sizeof settings) &&
                    !memcmp(&bindings, &a->gameBindings, sizeof bindings),
                "conflicting configuration preserves settings, bindings and held input");
        input(g, &(fw_game_event_t){.type = FW_GAME_KEY_UP, .key = FW_KEY_A, .action = -1});
        pointer(g, .25f, .75f);
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1024, 768}, false), "4:3 resize");
        }
        break;
    }
    case 1:
        pointer(g, .25f, .75f);
        if (a->headless) {
            preparation_start(g);
            a->script = 5;
            return;
        }
        if (!(rendered & 1)) {
            return;
        }
        preparation_focus(a, false);
        pausedTick = a->round.tick;
        pausedFrame = a->fallFrame;
        REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1680, 720}, false), "paused resize");
        break;
    case 2:
        if (!(rendered & 2)) {
            return;
        }
        pointer(g, .75f, .25f);
        break;
    case 3:
        if (!(rendered & 4)) {
            return;
        }
        pointer(g, .995f, .25f);
        preparation_focus(a, true);
        break;
    case 4:
        if (!(rendered & 8)) {
            return;
        }
        preparation_start(g);
        break;
    case 5:
        if (a->screen != LIVE) {
            return;
        }
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1024, 768}, false), "live resize");
        }
        break;
    case 6:
        if (!a->headless && a->prep.sourceView.viewport.width != 1024) {
            return;
        }
        pointer(g, .25f, .75f);
        break;
    case 7:
        if (!a->headless && !(rendered & 16)) {
            return;
        }
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1680, 720}, false),
                    "wide live resize");
        }
        break;
    case 8:
        if (!a->headless && a->prep.sourceView.viewport.width != 1680) {
            return;
        }
        pointer(g, .75f, .25f);
        break;
    case 9:
        if (!a->headless && !(rendered & 32)) {
            return;
        }
        leave(g);
        start(g, fixture(a, "presentation_surface"));
        break;
    case 10:
        if (!a->headless && !(rendered & 64)) {
            return;
        }
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1024, 768}, false), "embedded resize");
        }
        break;
    case 11:
        if (!a->headless && !(rendered & 128)) {
            return;
        }
        preparation_start(g);
        break;
    case 12:
        if (!a->headless && !(rendered & 256)) {
            return;
        }
        if (!a->headless) {
            REQUIRE(fw_window_set_mode(g->window, (fw_window_size_t){1680, 720}, false), "intro resize");
        }
        break;
    case 13:
        if (!a->headless && !(rendered & 512)) {
            return;
        }
        leave(g);
        start(g, fixture(a, "presentation_surface"));
        preparation_action(g, 1, 1);
        preparation_start(g);
        preparation_tick(g);
        REQUIRE(a->prep.flow.phase == LC_PREP_COUNTDOWN, "sub-tick phases finish in order");
        puts("PASS surface contracts: binding ownership, physics redraw, reticle and clipping");
        fw_game_exit(g, 0);
        return;
    default:
        REQUIRE(false, "unexpected stage");
    }
    ++a->script;
}
static bool near(float a, float b) { return fabsf(a - b) < 1; }
static bool reticle(const App *a, bool aligned) {
    unsigned strokes = 0;
    float x = 0, y = 0;
    LcRect v = a->prep.viewport;
    LcRect area = {a->xoff + v.x * a->scale, a->yoff + v.y * a->scale, v.w * a->scale, v.h * a->scale};
    for (unsigned k = 0; k < a->ui.count; ++k) {
        const fw_ui_quad_t *q = a->ui.quads + k;
        if (q->color[3] != 240) {
            continue;
        }
        ++strokes;
        fw_ui_rect_t r = {q->rect.x * a->ui.scale, q->rect.y * a->ui.scale, q->rect.w * a->ui.scale,
                          q->rect.h * a->ui.scale};
        x += r.x + r.w / 2;
        y += r.y + r.h / 2;
        if (a->screen == HOW && (r.x < area.x - .1f || r.y < area.y - .1f ||
                                 r.x + r.w > area.x + area.w + .1f || r.y + r.h > area.y + area.h + .1f)) {
            return false;
        }
    }
    return !aligned || (strokes == 4 && near(x / 4, a->pointerX) && near(y / 4, a->pointerY));
}
static bool clipping(const App *a, fw_frame_info_t info) {
    LcRect v = a->prep.viewport;
    LcRect area = a->screen == HOW ? (LcRect){a->xoff + v.x * a->scale, a->yoff + v.y * a->scale,
                                              v.w * a->scale, v.h * a->scale}
                                   : (LcRect){0, 0, info.width, info.height};
    unsigned rectangles = 0, images = 0, words = 0;
    for (unsigned k = 0; k < a->ui.count; ++k) {
        const fw_ui_quad_t *q = a->ui.quads + k;
        unsigned color = q->color[0] << 16 | q->color[1] << 8 | q->color[2];
        bool rectangle = color >= 0xfe4210 && color < 0xfe4214;
        bool text = color >= 0xa04010 && color < 0xa04014;
        bool image = q->color[3] == 201 && q->color_glyph == 2;
        if (color == 0x876543) {
            return false; /* Fully outside. */
        }
        if (!rectangle && !text && !image) {
            continue;
        }
        fw_ui_rect_t r = {q->rect.x * a->ui.scale, q->rect.y * a->ui.scale, q->rect.w * a->ui.scale,
                          q->rect.h * a->ui.scale};
        if (r.x < area.x - .1f || r.y < area.y - .1f || r.x + r.w > area.x + area.w + .1f ||
            r.y + r.h > area.y + area.h + .1f) {
            return false;
        }
        if (rectangle) {
            unsigned edge = color - 0xfe4210;
            if (!near(r.w, .1f * area.w) || !near(r.h, .1f * area.h)) {
                return false;
            }
            rectangles |= 1u << edge;
        } else if (text) {
            words |= 1u << (color - 0xa04010);
        } else {
            unsigned edge = near(r.x, area.x)                  ? 0
                            : near(r.x + r.w, area.x + area.w) ? 1
                            : near(r.y, area.y)                ? 2
                                                               : 3;
            float side = .16f * area.h;
            if (!near(r.w, side * (edge < 2 ? .5f : 1)) || !near(r.h, side * (edge < 2 ? 1 : .5f)) ||
                !near(q->uv.x, edge == 0 ? 256 : 0) || !near(q->uv.y, edge == 2 ? 256 : 0) ||
                !near(q->uv.w, edge < 2 ? 256 : 512) || !near(q->uv.h, edge < 2 ? 512 : 256)) {
                fprintf(stderr, "image edge %u: rect %.1f %.1f uv %.1f %.1f %.1f %.1f\n", edge, r.w, r.h,
                        q->uv.x, q->uv.y, q->uv.w, q->uv.h);
                return false;
            }
            images |= 1u << edge;
        }
    }
    if (rectangles != 15 || images != 15 || words != 15) {
        fprintf(stderr, "edge masks: rect %x image %x text %x\n", rectangles, images, words);
        return false;
    }
    return true;
}
bool surface_cases_presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    unsigned bit = a->script >= 1 && a->script <= 4     ? 1u << (a->script - 1)
                   : a->script == 7                     ? 16
                   : a->script == 9                     ? 32
                   : a->script >= 10 && a->script <= 13 ? 1u << (a->script - 4)
                                                        : 0;
    if (!bit || (rendered & bit) || (a->script == 1 && a->round.tick < 8) ||
        (a->script == 4 && a->round.tick < pausedTick + 5) ||
        (a->script == 10 && a->prep.practiceTick < 4)) {
        return false;
    }
    bool ok = true;
    if (bit <= 8) {
        unsigned prefix = a->script >= 3 ? 1 : 0;
        ok = reticle(a, a->script == 1 || a->script == 3) && a->scene.fragments == prefix + 1 &&
             a->fallFrame.limb[prefix].count == 3 && (!prefix || !a->fallFrame.limb[0].count) &&
             a->scene.marks.sequence >= 1;
        FallFrame frame = a->fallFrame;
        unsigned tick = a->round.tick;
        for (unsigned k = 0; k < 3; ++k) {
            (void)fw_game_play_view(g, fw_game_alpha(g));
            ok &= a->scene.fragments == prefix + 1 && a->round.tick == tick &&
                  !memcmp(&frame, &a->fallFrame, sizeof frame);
        }
        if (a->script == 2) {
            ok &= a->round.tick == pausedTick && !memcmp(&pausedFrame, &frame, sizeof frame);
        }
        if (a->script == 3) {
            ok &= a->round.tick == pausedTick &&
                  !memcmp(&pausedFrame.limb[0], &frame.limb[1], sizeof frame.limb[1]);
        }
        if (a->script == 4) {
            ok &= memcmp(&pausedFrame.limb[0], &frame.limb[1], sizeof frame.limb[1]) != 0;
        }
    } else if (bit <= 32) {
        ok = reticle(a, true);
    } else {
        ok = clipping(a, info);
        if (a->screen == HOW) {
            const FallMotion *motion = fall_motion(a);
            ok &= !a->round.tick && a->scene.markTick == a->prep.practiceTick && a->scene.fragments == 1 &&
                  a->fallFrame.limb[0].count == 3 && motion[0].active && fabsf(motion[0].hips.x) > .01f &&
                  fabsf(a->scene.eye.x - motion[0].hips.x) < .001f;
        }
    }
    if (!ok) {
        fprintf(stderr, "FAIL rendered surface stage %d, fragments %u\n", a->script, a->scene.fragments);
        fw_game_exit(g, 1);
        return false;
    }
    printf("PASS rendered surface stage %d %ux%u %s\n", a->script, info.width, info.height,
           a->profile.theme == 3 ? "Midas" : "base");
    rendered |= bit;
    return true;
}
