#include "host.h"
#include <fieldwork/window.h>

#define CHECK(test, message)                                                                               \
    do {                                                                                                   \
        if (!(test)) {                                                                                     \
            fprintf(stderr, "FAIL ownership stage %d: %s (%s)\n", a->script, message, a->notice);          \
            fw_game_exit(g, 1);                                                                            \
            return;                                                                                        \
        }                                                                                                  \
    } while (0)

static unsigned rendered, waited;
static FallFrame frozen;
static double frozenAge;
static unsigned frozenTick;
static int package(App *a) {
    for (int i = 0; i < a->total; ++i) {
        if (!strcmp(a->items[i].id, "presentation_ownership")) {
            return i;
        }
    }
    return -1;
}
static void key(fw_game_t *g, bool down) {
    input(g, &(fw_game_event_t){
                 .type = down ? FW_GAME_KEY_DOWN : FW_GAME_KEY_UP, .key = FW_KEY_SPACE, .action = -1});
}
static bool captured_alternative(fw_game_t *g) {
    App *a = g->state;
    controls_clear(a);
    fw_game_event_t mouse = {.type = FW_GAME_POINTER_DOWN,
                             .button = 1,
                             .action = KEY_PRIMARY,
                             .x = a->xoff + 1180 * a->scale,
                             .y = a->yoff + 56 * a->scale};
    input(g, &mouse);
    bool ok = a->widgets.pressed && !a->round.held;
    key(g, true);
    ok &= a->round.held == ACTION && a->round.pressed == ACTION;
    controls_consume(a);
    key(g, false);
    ok &= !a->round.held && a->round.released == ACTION;
    restore_controls(g);
    ok &= !a->round.held && !a->round.pressed && !a->round.released;
    mouse.type = FW_GAME_POINTER_UP;
    mouse.x = mouse.y = 0; // Release capture without activating Pause.
    input(g, &mouse);
    return ok && !a->round.held && a->screen == LIVE;
}
static bool redraw(fw_game_t *g) {
    App *a = g->state;
    FallFrame frame = a->fallFrame;
    unsigned tick = a->prep.presentationTick, fragments = a->scene.fragments;
    float camera = a->scene.eye.x;
    for (unsigned i = 0; i < 3; ++i) {
        preparation_draw(a);
        if (tick != a->prep.presentationTick || memcmp(&frame, &a->fallFrame, sizeof frame) ||
            fragments != a->scene.fragments || fabsf(camera - a->scene.eye.x) > .0001f) {
            return false;
        }
    }
    return true;
}
static bool cast_poses(App *a) {
    fw_alloc_t *scratch = fw_alloc_create("cast test", 16u << 20, 0);
    if (!scratch) {
        return false;
    }
    bool ok = true;
    for (unsigned i = 0; i < 5; ++i) {
        fw_alloc_reset(scratch);
        fw_model_instance_t instance;
        ok &= avatar_actor_pose(a, i, &instance, scratch) != NULL;
        if (!a->headless) {
            ok &= a->avatar[i].model != NULL;
        }
    }
    if (!a->headless) {
        fw_alloc_reset(scratch);
        fw_scene_draw_t submitted = {0};
        scene(&(fw_scene_context_t){.state = a, .frame = scratch}, &submitted);
        for (unsigned i = 0; i < 5; ++i) {
            bool found = false;
            for (unsigned j = 0; j < submitted.model_batch_count; ++j) {
                found |= submitted.models[j].model == a->avatar[i].model;
            }
            ok &= found;
        }
    }
    fw_alloc_release(scratch);
    return ok;
}
static void allocation_cases(fw_game_t *g) {
    App *a = g->state;
    if (a->script++) {
        return;
    }
    a->bots = 1;
    start(g, package(a));
    bool practice = !strcmp(getenv("LC_ALLOCATION_CASES"), "practice");
    if (practice) {
        CHECK(a->prep.configured && !a->prep.customPracticeActive && !a->prep.practiceState,
              "initial practice allocation failure stays recoverable");
        preparation_focus(a, true);
        CHECK(!a->prep.focused, "failed instance cannot acquire input");
        preparation_start(g); // second allocation also fails
        CHECK(a->screen == HOW && !a->prep.practiceState, "failed retry cannot call ready");
        preparation_start(g); // third succeeds; ready asserts valid begin state
        CHECK(a->screen == COUNTDOWN, "retry reaches ready only after begin");
        start(g, a->current); // fourth fails
        CHECK(!a->prep.customPracticeActive && !a->prep.practiceState, "reentry failure is safe");
        preparation_action(g, 2, 1); // fifth succeeds through restart path
        CHECK(a->prep.customPracticeActive, "configuration restart can retry a failed instance");
        preparation_action(g, 2, 2); // sixth fails after disposing the previous instance
        CHECK(!a->prep.customPracticeActive && !a->prep.practiceState, "failed restart retires old state");
        preparation_focus(a, true);
        CHECK(!a->prep.focused, "failed restart cannot acquire input");
        preparation_start(g); // seventh succeeds
        CHECK(a->screen == COUNTDOWN, "restart allocation retry succeeds");
    } else {
        void *exercise = a->prep.practiceState;
        CHECK(exercise && a->prep.customPracticeActive, "practice created");
        preparation_start(g);
        CHECK(a->screen == HOW && a->prep.practiceState == exercise && a->prep.customPracticeActive &&
                  !a->prep.presentation,
              "presentation allocation failure retains practice");
        preparation_start(g);
        CHECK(a->screen == COUNTDOWN && a->prep.presentation, "presentation allocation retry succeeds");
    }
    leave(g);
    CHECK(!a->prep.practiceState && !a->prep.presentation && !a->falls, "failed-path teardown balanced");
    puts("PASS allocation failure, retry and ownership");
    fw_game_exit(g, 0);
}
void ownership_cases(fw_game_t *g) {
    App *a = g->state;
    CHECK(a->clock < 1600, "bounded progression");
    if (getenv("LC_ALLOCATION_CASES")) {
        allocation_cases(g);
        return;
    }
    switch (a->script) {
    case 0:
        a->bots = 1;
        a->profile.theme = getenv("LC_TEST_MIDAS") ? 3 : 0;
        CHECK(package(a) >= 0, "native fixture installed");
        start(g, package(a));
        CHECK(a->avatars == 5 && a->round.count == 2 && a->prep.context.count == 2,
              "scene cast independent of participants");
        CHECK(cast_poses(a), "five shared wardrobe poses available in practice");
        break;
    case 1:
        if (!a->headless && !(rendered & 1)) {
            return;
        }
        preparation_start(g);
        CHECK(a->prep.flow.eligible_count == 1 && prep_required(&a->prep.flow) == 1,
              "NPCs never enter electorate");
        break;
    case 2:
        if (a->prep.presentationTick < 12) {
            return;
        }
        CHECK(a->round.tick == 0 && a->fallFrame.pose[4].count && a->fallFrame.limb[0].count &&
                  a->scene.fragments == 1 && a->scene.markTick == a->prep.presentationTick,
              "independent cinematic fall, limb and physics clock");
        CHECK(a->scene.meter > 2.05f && cast_poses(a), "cinematic controller borrows solved NPC motion");
        if (!a->headless && !(rendered & 4)) {
            return;
        }
        CHECK(redraw(g), "cinematic redraw reuses solved bodies and branches");
        if (!a->headless) {
            CHECK(fw_window_set_mode(g->window, (fw_window_size_t){1024, 768}, false),
                  "resize physical presentation");
            (void)fw_game_play_view(g, fw_game_alpha(g));
            CHECK(redraw(g), "resized presentation preserves solved physics");
        }
        frozen = a->fallFrame;
        frozenAge = a->prep.flow.age;
        frozenTick = a->prep.presentationTick;
        pause_game(g, true);
        waited = 0;
        break;
    case 3:
        CHECK(a->screen == PAUSED && a->prep.flow.age == frozenAge &&
                  a->prep.presentationTick == frozenTick && !memcmp(&frozen, &a->fallFrame, sizeof frozen),
              "pause freezes presentation and solver");
        if (++waited < 3) {
            return;
        }
        pause_game(g, false);
        break;
    case 4:
        if (a->prep.flow.phase != LC_PREP_BRIEFING || a->prep.presentationTick < 12) {
            return;
        }
        CHECK(a->round.tick == 0 && a->fallFrame.pose[4].count && a->scene.fragments == 1 &&
                  a->scene.markTick == a->prep.presentationTick,
              "required briefing uses fresh physics clock");
        CHECK(a->scene.meter < 3 && redraw(g), "briefing discards preceding cinematic physics");
        if (!a->headless && !(rendered & 2)) {
            return;
        }
        if (!a->headless) {
            fw_game_event_t click = {.type = FW_GAME_POINTER_DOWN,
                                     .button = 1,
                                     .x = a->xoff + 1180 * a->scale,
                                     .y = a->yoff + 56 * a->scale};
            input(g, &click);
            click.type = FW_GAME_POINTER_UP;
            input(g, &click);
            CHECK(a->screen == PAUSED, "shared Pause works over opaque briefing");
            pause_game(g, false);
        }
        waited = 0;
        break;
    case 5:
        if (a->screen != LIVE || ++waited < 2) {
            return;
        }
        CHECK(!a->prep.presentation && !a->fallFrame.pose[4].count && !a->scene.actor[4].scale &&
                  !a->scene.fragments,
              "presentation resources and NPC physics cannot leak into live");
        if (!a->headless) {
            CHECK(captured_alternative(g), "captured mouse excluded from custom alternative holds");
        }
        start(g, a->current);
        preparation_action(g, 1, 0); // no required briefing on the repeated path
        preparation_action(g, 3, 1); // default/profile bindings
        preparation_start(g);
        CHECK(!a->prep.presentation && a->prep.flow.phase == LC_PREP_COUNTDOWN,
              "repeat without presentation never allocates presentation state");
        waited = 0;
        break;
    case 6:
        if (a->screen != LIVE || ++waited < 2) {
            return;
        }
        if (!a->headless) {
            CHECK(captured_alternative(g), "captured mouse excluded from profile alternative holds");
        }
        leave(g);
        start(g, package(a));
        preparation_start(g);
        break;
    case 7:
        if (a->prep.presentationTick < 12) {
            return;
        }
        CHECK(a->fallFrame.pose[4].count, "fresh session replays physical intro");
        preparation_vote(g);
        CHECK(a->prep.flow.phase == LC_PREP_BRIEFING && !a->fallFrame.pose[4].count &&
                  !a->fallFrame.limb[0].count,
              "skip clears bodies before required briefing begins");
        break;
    case 8:
        if (a->screen != LIVE) {
            return;
        }
        leave(g);
        start(g, package(a));
        preparation_start(g);
        break;
    case 9:
        if (a->prep.presentationTick < 12) {
            return;
        }
        CHECK(a->fallFrame.pose[4].count, "abort exercises a running body");
        preparation_close(g);
        CHECK(!a->prep.presentation && !a->prep.practiceState && !a->falls && !a->fallFrame.pose[4].count,
              "abort clears phase-owned instances and physics");
        leave(g); // Closing a second time must not repeat end callbacks.
        puts("PASS presentation physics, independent cast, cleanup, repeat allocation and admitted input");
        fw_game_exit(g, 0);
        return;
    default:
        CHECK(false, "unexpected stage");
    }
    ++a->script;
}
static bool inside(fw_ui_rect_t r, fw_ui_rect_t bounds) {
    return r.x >= bounds.x && r.y >= bounds.y && r.x + r.w <= bounds.x + bounds.w &&
           r.y + r.h <= bounds.y + bounds.h;
}
bool ownership_presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    (void)info;
    unsigned bit =
        a->script == 1                                                                               ? 1
        : a->script == 2 && a->prep.presentationTick >= 12                                           ? 4
        : a->script == 4 && a->prep.flow.phase == LC_PREP_BRIEFING && a->prep.presentationTick >= 12 ? 2
                                                                                                     : 0;
    if (!bit || (rendered & bit)) {
        return false;
    }
    bool ok = true;
    if (bit == 1) {
        unsigned number = 0, selected = 0;
        fw_ui_rect_t n = {100, 250, 170, 40}, s = {35, 340, 300, 42};
        for (unsigned k = 0; k < a->ui.count; ++k) {
            fw_ui_rect_t r = a->ui.quads[k].rect;
            number += inside(r, n);
            selected += inside(r, s);
        }
        ok = number >= 2 && selected >= 8;
        // Disabled guide blocks must not register interactive hit targets.
        for (unsigned k = 0; k < a->widgets.count; ++k) {
            fw_ui_rect_t r = a->widgets.items[k].box;
            if (inside(r, (fw_ui_rect_t){30, 220, 300, 165})) {
                ok = false;
            }
        }
    } else if (bit == 2) {
        int background = -1, pause = -1;
        float factor = a->scale / a->ui.scale;
        for (unsigned k = 0; k < a->ui.count; ++k) {
            const fw_ui_quad_t *q = &a->ui.quads[k];
            unsigned color = q->color[0] << 16 | q->color[1] << 8 | q->color[2];
            if (color == 0x602080) {
                background = (int)k;
            }
            fw_ui_rect_t r = q->rect;
            r.x = (r.x - a->xoff / a->ui.scale) / factor;
            r.y = (r.y - a->yoff / a->ui.scale) / factor;
            r.w /= factor;
            r.h /= factor;
            if (inside(r, (fw_ui_rect_t){1120, 30, 125, 55})) {
                pause = (int)k;
            }
        }
        ok = background >= 0 && pause > background;
    } else {
        ok = cast_poses(a) && a->fallFrame.pose[4].count && a->scene.fragments == 1;
    }
    if (!ok) {
        fprintf(stderr, "FAIL rendered ownership %u theme %d\n", bit, a->profile.theme);
        fw_game_exit(g, 1);
        return false;
    }
    rendered |= bit;
    printf("PASS rendered ownership %u theme %d\n", bit, a->profile.theme);
    return true;
}
