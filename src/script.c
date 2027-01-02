#include "asset_file.h"
#include "host.h"
#include "studio.h"
#include "body_physics_checks.h"
#include <fieldwork/decals.h>
#include <fieldwork/particles.h>
static void fail(fw_game_t *g, const char *why) {
    App *a = g->state;
    fprintf(stderr, "FAIL: %s (%s), tick %d, screen %d\n", why, a->notice, a->clock, a->screen);
    a->failed++;
    fw_game_exit(g, 1);
}
// Feed the same window events as a user. A smoke run always writes to a disposable folder.
static void studio_key(fw_game_t *g, int code) {
    input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = code});
}
static bool check_orbit(fw_game_t *g, Orbit *v, float x, float y) {
    App *a = g->state;
    Orbit save = *v;
    fw_game_event_t event = {.button = 3,
                             .type = FW_GAME_POINTER_DOWN,
                             .x = x * a->scale + a->xoff,
                             .y = y * a->scale + a->yoff};
    input(g, &event);
    event.type = FW_GAME_POINTER_MOVE;
    event.x += 14 * a->scale;
    event.y += 19 * a->scale;
    input(g, &event);
    bool ok = (a->screen == CLOSET ? v->x == save.x : v->x < save.x) && v->y > save.y && v->yaw == save.yaw;
    event.type = FW_GAME_POINTER_UP;
    input(g, &event);
    event.button = 1;
    event.type = FW_GAME_POINTER_DOWN;
    input(g, &event);
    event.type = FW_GAME_POINTER_MOVE;
    event.x += 24 * a->scale;
    input(g, &event);
    event.type = FW_GAME_POINTER_UP;
    input(g, &event);
    event.type = FW_GAME_POINTER_WHEEL;
    event.dy = 1;
    input(g, &event);
    ok = ok && v->zoom < save.zoom && v->yaw != save.yaw && !v->button;
    LcScene scene = {0};
    v->pitch = .55f;
    for (int i = 0; i < 3; i++) {
        v->y = -2.f + i * 1.5f;
        orbit_view(v, &scene, fw_vec3(0, .66f, 0), 4.28f, 0, .76f);
        ok = ok && scene.eye.y > .11f;
    }
    *v = save;
    return ok;
}
static void studio_click_at(fw_game_t *g, float x, float y) {
    App *a = g->state;
    fw_game_event_t e = {.type = FW_GAME_POINTER_DOWN,
                         .button = 1,
                         .x = x * a->scale + a->xoff,
                         .y = y * a->scale + a->yoff};
    input(g, &e);
    e.type = FW_GAME_POINTER_UP;
    input(g, &e);
}
static bool studio_click(fw_game_t *g, int code, int arg) {
    App *a = g->state;
    for (unsigned i = 0; i < a->widgets.count; i++) {
        Hit h = ui_hit(&a->widgets.items[i]);
        if (h.code != code || h.arg != arg) {
            continue;
        }
        studio_click_at(g, h.x + h.w * .5f, h.y + h.h * .5f);
        return true;
    }
    return false;
}
static bool click_joint(fw_game_t *g, const char *name) {
    App *a = g->state;
    Studio *s = a->studio;
    int joint = fw_rig_joint(a->avatar->rig, name);
    fw_joint_pose_t bone;
    fw_vec3_t pixel;
    return joint >= 0 && fw_pose_joint_world(s->pose, joint, &bone) &&
           fw_view_project(&s->camera, bone.position, &pixel) && fw_game_click(g, pixel.x, pixel.y);
}

static bool studio_scroll_end(fw_game_t *g, int code) {
    App *a = g->state;
    Studio *s = a->studio;
    bool left = code == ST_SCROLL_MODEL;
    StudioScroll b = left ? s->layout.library : s->layout.motions;
    int end = left ? library_start(s, s->tab + 1) : s->clipCount;
    int start = left ? library_start(s, s->tab) : 0;
    if (end - start <= b.rows) {
        return true;
    }
    for (unsigned i = 0; i < a->widgets.count; i++) {
        Hit h = ui_hit(&a->widgets.items[i]);
        if (h.code != code) {
            continue;
        }
        fw_game_event_t e = {.type = FW_GAME_POINTER_DOWN,
                             .button = 1,
                             .x = (h.x + h.w / 2) * a->scale + a->xoff,
                             .y = (b.thumb + 4) * a->scale + a->yoff};
        input(g, &e);
        e.type = FW_GAME_POINTER_MOVE;
        e.y = (b.top + b.height) * a->scale + a->yoff;
        input(g, &e);
        e.type = FW_GAME_POINTER_UP;
        input(g, &e);
        return !s->scrollDrag && (left ? s->firstModel : s->firstClip) == end - b.rows;
    }
    return false;
}
static int studio_test_row(const Studio *s, const char *target) {
    for (int i = 0; i < s->clipCount; ++i) {
        if (!strcmp(s->clips[i].target, target)) {
            return i;
        }
    }
    return -1;
}
static void reveal_studio_clip(fw_game_t *g, Studio *s, const char *target) {
    int row = studio_test_row(s, target);
    if (row >= 0 && (row < s->firstClip || row >= s->firstClip + s->layout.motions.rows)) {
        studio_action(g, ST_SCROLL_CLIP, row - s->firstClip);
    }
}
// Use a disposable clip in the test export directory. Never edit library assets.
static bool inspect_live_clip(fw_game_t *g, Studio *s) {
    int slot = studio_test_row(s, "button_press");
    if (slot < 0) {
        return false;
    }
    int original = s->file.count;
    studio_action(g, ST_CLIP, slot);
    StudioMotion *clip = s->clips + slot;
    char file[640];
    SET(file, "%.600s/probe.clip", s->folder);
    if (SDL_GetPathInfo(file, NULL) || !SDL_CopyFile(LC_FILE(clip->path), file)) {
        return false;
    }
    SET(clip->path, "%s", file);
    s->sourceTree = false;
    s->playing = false;
    s->time = s->duration * .25f;
    s->speed = .5f;
    s->loop = false;
    const char *versions[] = {"incomplete", "1 1\nMissingBone - 0 0 0 1\n", "2 2\nHips - 0 0 0 1 0 0 0 1\n",
                              "4 2\nHips - 0 0 0 1 0 0 0 1\n"};
    for (unsigned i = 0; i < ARRAY(versions); ++i) {
        const Track *before = s->current.clip.tracks;
        if (!SDL_SaveFile(file, versions[i], strlen(versions[i]))) {
            return false;
        }
        for (int tick = 0; tick < RATE / 2; ++tick) {
            studio_tick(g);
        }
        if (s->clip != slot || !s->pose || s->loop || s->speed != .5f ||
            s->current.binding.clip != &s->current.clip) {
            return false;
        }
        if (i < 2) {
            studio_action(g, ST_MERGE, slot);
            if (!s->error || s->current.clip.tracks != before || s->file.count != original || s->playing) {
                return false;
            }
        } else if (i == 2) {
            if (s->error || s->playing || s->keys != 2 || s->duration != 2 || s->time != .5f) {
                return false;
            }
            s->playing = true;
        } else if (!s->playing || s->duration != 4 || s->time <= 1 || s->time > 1.6f) {
            return false;
        }
    }
    return true;
}
static void inspect_studio(fw_game_t *g) {
    static fw_vec3_t beforeImpulse;
    App *a = g->state;
    if (a->clock == 1) {
        if (!getenv("LICORNUS_EXPORT_DIR")) {
            fail(g, "studio requires an isolated export folder");
            return;
        }
        studio_key(g, FW_KEY_F6);
        if (!a->studio || !a->avatars || a->studio->clipCount < 2) {
            fail(g, "studio startup");
            return;
        }
        printf("Studio: %d models, %d wardrobe parts, %d clips\n", a->studio->partStart,
               a->studio->faceStart - a->studio->partStart, a->studio->clipCount);
        return;
    }
    Studio *s = a->studio;
    if (!s) {
        fail(g, "studio closed unexpectedly");
        return;
    }
    if (getenv("LC_STUDIO_RELOAD")) {
        if (!inspect_live_clip(g, s)) {
            return fail(g, "animation reload");
        }
        puts("Model Studio animation reload passed");
        return fw_game_exit(g, 0);
    }
    switch (a->clock) {
    case 2:
        if (!studio_click(g, ST_MODEL, 3)) {
            fail(g, "model selection");
            return;
        }
        studio_key(g, FW_KEY_UP);
        if (s->model != 2 || !check_orbit(g, &s->view, 635, 300)) {
            return fail(g, "model arrows or camera");
        }
        studio_key(g, FW_KEY_DOWN);
        studio_key(g, FW_KEY_RIGHT);
        studio_key(g, FW_KEY_END);
        if (s->model != 3 || s->clip != s->clipCount - 1 ||
            s->firstClip + s->layout.motions.rows <= s->clip) {
            return fail(g, "clip focus or scroll");
        }
        studio_key(g, FW_KEY_HOME);
        studio_key(g, FW_KEY_DOWN);
        if (s->clip != 1) {
            return fail(g, "clip arrows");
        }
        // The preferred row changes without seeking or losing its export name.
        s->time = s->duration * .25f;
        s->playing = false;
        studio_action(g, ST_FIT, FIT_FEMALE);
        if (s->clip != 1 || strcmp(s->current.clip.name, "walk_f") ||
            strcmp(s->clips[1].target, "walk_f") || s->playing || fabsf(s->time - .25f) > .001f) {
            return fail(g, "female walk preview");
        }
        studio_action(g, ST_FIT, FIT_MALE);
        if (s->clip != 1 || strcmp(s->current.clip.name, "walk") || s->playing ||
            fabsf(s->time - .25f) > .001f) {
            return fail(g, "default walk preview");
        }
        break;
    case 3:
        if (!fw_renderer_asset_stats(g->renderer).hdr_bytes) {
            fail(g, "missing HDR material pass");
            return;
        }
        if (s->keys > 1 && s->keys <= STUDIO_KEY_LIMIT) {
            // A click near a diamond selects the exact key, unlike the continuous ruler above it.
            fw_ui_rect_t r = s->layout.ruler;
            float x = r.x + r.w / (s->keys - 1) - 3;
            studio_click_at(g, x, s->layout.keyY);
            if (fabsf(s->time - s->duration / (s->keys - 1)) > .0001f) {
                fail(g, "timeline key snap");
                return;
            }
            studio_click_at(g, x, r.y + 12);
            if (fabsf(s->time - s->duration * (x - r.x) / r.w) > .0001f) {
                fail(g, "continuous timeline scrub");
                return;
            }
        }
        if (!s->pose || !studio_click(g, ST_SEEK, 0) || s->playing ||
            fabsf(s->time - .5f * s->duration) > .002f) {
            fail(g, "seek");
            return;
        }
        studio_key(g, FW_KEY_B);
        // More installed games can push the merge fixtures below the visible rows.
        reveal_studio_clip(g, s, "button_press");
        break;
    case 4:
        studio_key(g, FW_KEY_B);
        input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_RIGHT, .shift = true});
        if (s->time <= .5f * s->duration ||
            !studio_click(g, ST_MERGE, studio_test_row(s, "button_press")) || !s->file.existing) {
            fail(g, "first merge");
            return;
        }
        reveal_studio_clip(g, s, "ride");
        break;
    case 5:
        if (!studio_click(g, ST_MERGE, studio_test_row(s, "ride")) || !model_contains(&s->file, "ride")) {
            fail(g, "second merge");
            return;
        }
        break;
    case 6:
        if (!studio_click(g, ST_FINAL, 0) || !s->finalView || !s->embedded ||
            s->clipCount != s->file.count) {
            fail(g, "reopen merged GLB");
            return;
        }
        break;
    case 7:
        if (!studio_click(g, ST_FINAL, 0) || s->clipCount != s->localCount) {
            fail(g, "restore external library");
            return;
        }
        if (!studio_click(g, ST_SEEK, 0) || !studio_click(g, ST_RAGDOLL, 0)) {
            fail(g, "physics button");
            return;
        }
        break;
    case 8:
        if (!s->falling || !s->pose) {
            fail(g, s->notice);
            return;
        }
        if (!studio_click(g, ST_KICK, 0)) {
            fail(g, "impulse button");
            return;
        }
        break;
    case 9: {
        if (!s->aiming || !s->playing || !s->simulated || fabsf(s->time - s->duration * .5f) > .002f) {
            return fail(g, "running from release pose");
        }
        if (getenv("LC_AIM_BENCH")) {
            int hits = 0;
            uint64_t start = SDL_GetTicksNS();
            for (int j = 0; j < 64; j++) {
                float x = (550 + 3 * j) * a->scale + a->xoff;
                float y = (312 + (j % 5) * 13) * a->scale + a->yoff;
                hits += studio_target(a, x, y, NULL, NULL) >= 0;
            }
            printf("Studio aim %.3f ms per ray, %d / 64 hits\n", (SDL_GetTicksNS() - start) / 64000000.,
                   hits);
        }
        studio_click_at(g, s->layout.view.x + 20, 165);
        if (!s->aiming || s->kick) {
            return fail(g, "target miss");
        }
        const fw_rig_t *rig = a->avatar->rig;
        for (unsigned j = 0; j < fw_rig_joint_count(rig) && !s->kick; j++) {
            fw_joint_pose_t joint;
            fw_vec3_t pt;
            if (strstr(fw_rig_joint_name(rig, j), "Hand") && fw_pose_joint_world(s->pose, j, &joint) &&
                fw_view_project(&s->camera, joint.position, &pt)) {
                studio_click_at(g, (pt.x - a->xoff) / a->scale, (pt.y - a->yoff) / a->scale);
            }
        }
        if (!s->kick || !s->aiming || !s->hitPart) {
            return fail(g, "select physical limb");
        }
        if (!fw_ragdoll_center(s->dolls.world, s->actor.id, &beforeImpulse)) {
            return fail(g, "impulse starting centre");
        }
        printf("Picked %s at %.3f\n", s->actor.form->names[s->hitPart], s->time);
        break;
    }
    case 10:
        if (s->kick || !s->playing || !s->simulated || !s->markerTicks) {
            return fail(g, "live impulse marker");
        }
        break;
    case 12: {
        if (!s->simulated || s->kick || !s->playing) {
            return fail(g, "physics transport");
        }
        studio_key(g, FW_KEY_SPACE);
        fw_vec3_t p;
        if (!s->dolls.world || !fw_ragdoll_center(s->dolls.world, s->actor.id, &p) ||
            !isfinite(p.x + p.y + p.z)) {
            return fail(g, "impulse response");
        }
        // Mass distribution can change the resting centre height. Check that
        // the click actually moved it horizontally in the impulse direction.
        float travel = ((p.x - beforeImpulse.x) * s->impulse.x + (p.z - beforeImpulse.z) * s->impulse.z) /
                       hypotf(s->impulse.x, s->impulse.z);
        printf("Impulse centre %.3f %.3f %.3f, directed travel %.3f m\n", p.x, p.y, p.z, travel);
        if (!isfinite(travel) || travel < .01f) {
            return fail(g, "impulse response");
        }
        break;
    }
    case 13:
        if (s->playing) {
            return fail(g, "physics pause");
        }
        if (!studio_click(g, ST_AXIS, 0) || fabsf(s->view.yaw + LC_PI * .5f) > .001f) {
            fail(g, "side view");
        }
        break;
    case 14:
        if (!studio_click(g, ST_AXIS, 1) || s->view.pitch > -1.56f) {
            fail(g, "top view");
        }
        break;
    case 15:
        if (!studio_click(g, ST_AXIS, 2) || s->view.pitch || s->view.yaw) {
            fail(g, "front view");
        }
        studio_key(g, FW_KEY_R);
        break;
    case 16:
        if (s->dolls.world || !s->pose) {
            fail(g, "restore pose");
            return;
        }
        if (!studio_scroll_end(g, ST_SCROLL_CLIP) || !studio_click(g, ST_TAB, 1)) {
            fail(g, "clip scrollbar");
        }
        break;
    case 17:
        if (!studio_scroll_end(g, ST_SCROLL_MODEL) || !studio_click(g, ST_TAB, 0)) {
            fail(g, "library scrollbar");
        }
        break;
    case 18:
    case 19: {
        int k = 0;
        for (int j = 0; j < s->partStart; j++) {
            if (s->models[j].kind == ST_PROP && k++ == a->clock - 18) {
                studio_action(g, ST_MODEL, j);
                if (!s->models[j].library || s->clipCount || a->avatars) {
                    fail(g, "prop model");
                    return;
                }
                break;
            }
        }
        break;
    }
    case 20:
        studio_action(g, ST_MODEL, 0);
        break;
    case 21:
        if (!s->file.existing || !model_contains(&s->file, "button_press") ||
            !model_contains(&s->file, "ride")) {
            fail(g, "export persistence");
            return;
        }
        // The default Humanoid and exported GLB use a different loader from wardrobe outfits.
        // Click through Fieldwork rather than calling the target handler directly.
        if (!studio_click(g, ST_SEEK, 0) || !studio_click(g, ST_KICK, 0)) {
            return fail(g, "arm raw model");
        }
        break;
    case 22:
    case 26: {
        bool saved = a->clock == 26;
        if (!s->aiming || s->dolls.world || s->playing || s->finalView != saved) {
            return fail(g, "unchanged aimed pose");
        }
        if (!click_joint(g, saved ? "LeftLowerLeg" : "RightHand")) {
            return fail(g, "inject posed limb click");
        }
        break;
    }
    case 23:
    case 27:
        if (!s->kick) {
            fprintf(stderr, "Target missed: %s\n", s->notice);
            return fail(g, "queue limb impulse");
        }
        break;
    case 24:
    case 28: {
        bool saved = a->clock == 28;
        if (!s->dolls.world || !s->simulated || !s->markerTicks || !s->playing || !s->falling ||
            !(saved ? strstr(s->actor.form->names[s->hitPart], "Leg") != NULL
                    : (strstr(s->actor.form->names[s->hitPart], "Arm") ||
                       strstr(s->actor.form->names[s->hitPart], "Hand")))) {
            return fail(g, saved ? "saved model limb impulse" : "default model limb impulse");
        }
        printf("Impulse on %s: %s\n", saved ? "saved GLB" : "Humanoid", s->actor.form->names[s->hitPart]);
        studio_key(g, FW_KEY_R);
        if (saved) {
            break;
        }
        if (!studio_click(g, ST_FINAL, 0) || !s->finalView) {
            return fail(g, "open saved model to aim");
        }
        break;
    }
    case 25:
        if (!studio_click(g, ST_SEEK, 0) || !studio_click(g, ST_KICK, 0)) {
            return fail(g, "arm saved model");
        }
        break;
    case 29:
        studio_key(g, FW_KEY_ESCAPE);
        if (a->screen != HOME || a->studio || a->avatars) {
            fail(g, "studio cleanup");
            return;
        }
        puts("Model Studio smoke passed");
        fw_game_exit(g, 0);
        break;
    }
}

static bool verify_colliders(const Studio *s) {
    const Ragdolls *d = &s->dolls;
    const DollForm *full = d->forms[0][0];
    if (!full || !s->actor.form || !s->actor.id.value || d->count > LC_REGION_COUNT) {
        return false;
    }
    unsigned total = fw_ragdoll_shapes(d->world, s->actor.id, NULL, 0);
    if (!total || total != s->actor.form->count) {
        return false;
    }
    for (unsigned i = 0; i < d->count; i++) {
        const Limb *part = d->limb + i;
        unsigned n = fw_ragdoll_shapes(d->world, part->id, NULL, 0);
        const DollForm *form = d->forms[0][BODY_LAYOUTS + part->region];
        if (n != (part->region == LC_HEAD ? 1u : 3u) || !form || n != form->count) {
            return false;
        }
        for (unsigned j = 0; j < n; ++j) {
            for (unsigned k = 0; k < s->actor.form->count; ++k) {
                if (!strcmp(form->names[j], s->actor.form->names[k])) {
                    return false;
                }
            }
        }
        total += n;
    }
    fw_debris_stats_t stats = fw_ragdoll_stats(d->world);
    return total == full->count && stats.bodies == total && stats.bursts == d->count + 1;
}

static unsigned landing_pools(const LcMarks *marks) {
    unsigned pools = 0;
    for (unsigned j = 0; j < marks->sequence && j < LC_MARKS; ++j) {
        pools += marks->ring[j].kind == LC_BLOOD_POOL;
    }
    return pools;
}

static void inspect_standup(fw_game_t *g) {
    App *a = g->state;
    Studio *s = a->studio;
    if (a->clock == 1) {
        studio_key(g, FW_KEY_F6);
        return;
    }
    if (!s || !a->avatars) {
        return fail(g, "stand up startup");
    }
    switch (a->clock) {
    case 2:
        if (studio_click(g, ST_STAND, 0) || !studio_click(g, ST_RAGDOLL, 0)) {
            return fail(g, "stand up button availability");
        }
        break;
    case 3:
        for (unsigned t = 0; t < RATE; ++t) {
            studio_tick(g);
        }
        break;
    case 4:
        if (!studio_click(g, ST_STAND, 0)) {
            return fail(g, "stand up toolbar click");
        }
        break;
    case 5:
        if (!s->rise.active || s->falling || s->actor.id.value || !s->pose) {
            return fail(g, "stand up transition");
        }
        studio_key(g, FW_KEY_SPACE);
        break;
    case 10:
        if (s->playing || s->rise.elapsed != 0) {
            return fail(g, "paused stand up");
        }
        studio_key(g, FW_KEY_SPACE);
        if (!studio_click(g, ST_SPEED, 0) || s->speed != 2) {
            return fail(g, "stand up speed control");
        }
        break;
    case 90:
        if (s->rise.active || s->falling || !s->pose || !s->playing || !studio_click(g, ST_RAGDOLL, 0)) {
            return fail(g, "stand up finish and reset");
        }
        break;
    case 91:
        if (s->dolls.world || s->rise.motion[0].binding.clip || !studio_click(g, ST_BACK, 0)) {
            return fail(g, "stand up teardown");
        }
        puts("Stand up toolbar smoke passed");
        fw_game_exit(g, 0);
        break;
    }
}

static void inspect_laser(fw_game_t *g) {
    App *a = g->state;
    Studio *s = a->studio;
    if (a->clock == 1) {
        studio_key(g, FW_KEY_F6);
        return;
    }
    // Give Home a full update and draw between exits. Input reaches
    // the host before the next fixed update has rebuilt the scene.
    if (a->clock >= 90) {
        switch (a->clock) {
        case 91:
        case 94:
        case 97:
            if (a->screen != HOME || s || a->avatars || a->scene.fragments || !a->widgets.count ||
                !fw_game_tap_key(g, a->clock == 97 ? FW_KEY_RETURN : FW_KEY_F6)) {
                return fail(g, "home after Studio");
            }
            break;
        case 92:
        case 95:
            if (!s || !fw_game_tap_key(g, a->clock == 92 ? FW_KEY_F6 : FW_KEY_ESCAPE)) {
                return fail(g, "leave reopened Studio");
            }
            break;
        case 98:
            if (a->screen != BROWSE) {
                return fail(g, "open Quick Play after Studio");
            }
            puts("Laser smoke passed");
            fw_game_exit(g, 0);
            break;
        }
        return;
    }
    if (!s || !a->avatars) {
        return fail(g, "laser startup");
    }
    switch (a->clock) {
    case 2:
        if (!studio_click(g, ST_COLLISIONS, 0) || !studio_click(g, ST_SEEK, 0) ||
            !studio_click(g, ST_TOOLS, 0)) {
            return fail(g, "open tools");
        }
        break;
    case 3: {
        fw_ui_rect_t b = s->layout.toolField;
        if (!s->tools.open || s->dolls.world) {
            return fail(g, "tool popup");
        }
        studio_click_at(g, b.x + b.w / 2, b.y + b.h + 57);
        if (!s->laser || s->tools.open || !s->aiming || s->playing || s->dolls.world) {
            return fail(g, "arm laser");
        }
        break;
    }
    case 4:
        studio_click_at(g, 640, 318);
        if (s->cut || s->dolls.world || !click_joint(g, "RightHand")) {
            return fail(g, "torso rejection or laser click");
        }
        break;
    case 6:
        if (!s->falling || !s->playing || s->actor.missing != (1u << LC_RIGHT_ARM) ||
            a->scene.fragments != 1 || a->scene.fragment[0].region != LC_RIGHT_ARM ||
            !a->scene.bloodyCuts || !a->scene.marks.sequence || !verify_colliders(s)) {
            return fail(g, "laser hit");
        }
        studio_key(g, FW_KEY_SPACE);
        break;
    case 7:
        if (s->simulated != 1 || !click_joint(g, "LeftLowerLeg")) {
            return fail(g, "pause and retarget");
        }
        break;
    case 9:
        if (s->actor.missing != ((1u << LC_RIGHT_ARM) | (1u << LC_LEFT_LEG)) || a->scene.fragments != 2) {
            return fail(g, "multiple cuts");
        }
        break;
    case 67: {
        unsigned pools = landing_pools(&a->scene.marks), seq = a->scene.marks.sequence;
        printf("Laser: %u colliders on torso, %u loose limbs, %u pools and %u total stamps\n",
               s->actor.form->count, s->dolls.count, pools, seq);
        if (s->attached != s->actor.form->count || s->shapeCount != s->attached + 6 ||
            !verify_colliders(s) || pools != 2 || (a->blood && a->markSequence != seq)) {
            return fail(g, "debris and floor marks");
        }
        studio_key(g, FW_KEY_R);
        break;
    }
    case 68:
        if (s->dolls.world || s->actor.missing || a->scene.fragments || a->markSequence ||
            !studio_click(g, ST_KICK, 0) || !s->laser || !s->aiming || !click_joint(g, "Head")) {
            return fail(g, "restore pose");
        }
        break;
    case 70:
        if (s->actor.missing != (1u << LC_HEAD) || !verify_colliders(s) ||
            !fw_ragdoll_snapshot_valid(&a->fallFrame.limb[0])) {
            return fail(g, "head collider");
        }
        break;
    case 79: {
        studio_key(g, FW_KEY_SPACE);
        studio_key(g, FW_KEY_I);
        fw_vec3_t pos, pixel;
        if (!fw_ragdoll_center(s->dolls.world, s->dolls.limb[0].id, &pos) ||
            !fw_view_project(&s->camera, pos, &pixel) || !fw_game_click(g, pixel.x, pixel.y)) {
            return fail(g, "target detached head");
        }
        break;
    }
    case 81:
        if (s->hitLimb.value != s->dolls.limb[0].id.value || !s->markerTicks || !s->playing) {
            return fail(g, "impulse on detached head");
        }
        break;
    case 85:
        if (!studio_click(g, ST_SEEK, 0)) {
            return fail(g, "seek after head impulse");
        }
        break;
    case 86:
        if (s->dolls.world || s->actor.missing || a->scene.fragments || a->markSequence ||
            !studio_click(g, ST_TOOLS, 0)) {
            return fail(g, "seek restores character");
        }
        studio_key(g, FW_KEY_DOWN);
        studio_key(g, FW_KEY_UP);
        studio_key(g, FW_KEY_RETURN);
        if (s->laser || s->tools.open || !s->aiming) {
            return fail(g, "switch back to impulse");
        }
        if (!studio_click(g, ST_TOOLS, 0)) {
            return fail(g, "open laser before leaving");
        }
        studio_key(g, FW_KEY_DOWN);
        studio_key(g, FW_KEY_RETURN);
        if (!s->laser || !click_joint(g, "RightHand")) {
            return fail(g, "cut before leaving");
        }
        break;
    case 89:
        if (!s->dolls.count || !fw_game_click(g, 22 * a->scale + a->xoff, 22 * a->scale + a->yoff)) {
            return fail(g, "back arrow during fall");
        }
        break;
    }
}

static void inspect_faces(fw_game_t *g) {
    App *a = g->state;
    if (a->clock == 1) {
        studio_key(g, FW_KEY_F6);
        return;
    }
    Studio *s = a->studio;
    if (!s || s->modelsCount <= s->faceStart) {
        fail(g, "no face library");
        return;
    }
    int count = s->modelsCount - s->faceStart;
    int step = a->clock - 2;
    if (step == 2 * count) {
        printf("Previewed %d expressions on both heads\n", count);
        fw_game_exit(g, 0);
        return;
    }
    if (step == 0) {
        if (!studio_click(g, ST_TAB, 2)) {
            fail(g, "expression library button");
            return;
        }
    } else {
        int idx = s->faceStart + step % count;
        s->fit = step / count;
        s->firstModel =
            s->faceStart + lc_clamp(step % count - 4, 0, fmaxf(0, count - s->layout.library.rows));
        studio_action(g, ST_MODEL, idx);
    }
    if (!a->avatars || !a->avatar[0].model || !s->models[s->model].expression ||
        strcmp(a->avatar[0].faces.id[0], s->models[s->model].name)) {
        fail(g, "missing expression preview");
    }
}
static void inspect_decals(fw_game_t *g) {
    App *a = g->state;
    Studio *s = a->studio;
    if (a->clock == 1) {
        if (!getenv("LICORNUS_DECALS") || !getenv("LICORNUS_EXPORT_DIR")) {
            fail(g, "decal smoke needs an isolated file and export folder");
            return;
        }
        studio_key(g, FW_KEY_F6);
        return;
    }
    if (!s) {
        fail(g, "missing decal inspector");
        return;
    }
    switch (a->clock) {
    case 2:
        if (!studio_click(g, ST_DECALS, 0) || !s->editingDecals || !a->avatar[0].ink[0]) {
            fail(g, "decal tool");
        }
        break;
    case 3: {
        fw_animated_model_t *m = a->avatar[0].model;
        if (!studio_click(g, ST_ART, 1) || strcmp(a->avatar[0].faces.id[0], "smile") ||
            a->avatar[0].model != m) {
            fail(g, "live face selection");
        }
        break;
    }
    case 4: {
        float saved = a->decals.layer[DECAL_FACE].v[ANGLE];
        if (!studio_click(g, ST_ADJUST, (ANGLE + 1) * (saved > 0 ? -1 : 1)) ||
            s->draft.layer[DECAL_FACE].v[ANGLE] == saved || a->decals.layer[DECAL_FACE].v[ANGLE] != saved) {
            fail(g, "draft isolation");
        }
        break;
    }
    case 5:
        if (!studio_click(g, ST_RESET, 0) || s->draft.layer[DECAL_FACE].v[ANGLE] != 0 ||
            !studio_click(g, ST_LAYER, DECAL_LOGO) || !a->logos) {
            fail(g, "reset and logo selection");
        }
        break;
    case 6:
        if (!studio_click(g, ST_RESET, 0) || !studio_click(g, ST_ART, 1) ||
            !studio_click(g, ST_ADJUST, -(ALPHA + 1))) {
            fail(g, "logo preview");
        }
        // A non-frontal pose exercises inverse projection, including depth.
        s->view.yaw = .57f;
        break;
    case 7: {
        fw_game_event_t e = {.type = FW_GAME_POINTER_DOWN,
                             .button = 3,
                             .shift = true,
                             .x = 640 * a->scale + a->xoff,
                             .y = 318 * a->scale + a->yoff};
        input(g, &e);
        if (!s->placing) {
            return fail(g, "no posed torso hit");
        }
        e.type = FW_GAME_POINTER_MOVE;
        e.x += 5 * a->scale;
        input(g, &e);
        e.type = FW_GAME_POINTER_UP;
        input(g, &e);
        if (s->placing || s->draft.layer[DECAL_LOGO].v[DX] == 0 ||
            s->draft.layer[DECAL_LOGO].v[DZ] == default_decals.layer[DECAL_LOGO].v[DZ]) {
            fail(g, "direct placement");
        }
        break;
    }
    case 8: {
        Decals check;
        if (!studio_click(g, ST_SAVE, 0) || s->error || !decals_read(&check, decal_path()) ||
            memcmp(&check, &s->draft, sizeof check) || memcmp(&check, &a->decals, sizeof check)) {
            fail(g, "save and read back");
        }
        break;
    }
    case 9:
        if (!studio_click(g, ST_SEEK, 0) || !studio_click(g, ST_KICK, 0)) {
            fail(g, "physics with decals");
        }
        break;
    case 10:
        if (!s->aiming || s->simulated || s->playing || s->dolls.world || s->drop ||
            fabsf(s->time - s->duration * .5f) > .002f) {
            return fail(g, "arming impulse changed the release pose");
        }
        studio_click_at(g, s->layout.view.x + 20, 165);
        if (!s->aiming || s->kick || s->playing || s->dolls.world) {
            return fail(g, "miss started physics");
        }
        studio_key(g, FW_KEY_ESCAPE);
        if (s->aiming || s->playing || s->dolls.world) {
            return fail(g, "cancel started physics");
        }
        studio_key(g, FW_KEY_I);
        studio_click_at(g, 640, 318);
        if (!s->kick || !s->aiming || !s->playing) {
            return fail(g, "direct impulse target");
        }
        break;
    case 11:
        if (!s->falling || !s->playing || !s->simulated || !s->markerTicks ||
            fabsf(s->time - s->duration * .5f) > .002f) {
            return fail(g, "fall on first hit");
        }
        studio_key(g, FW_KEY_ESCAPE);
        if (s->aiming || !s->falling) {
            return fail(g, "cancel stopped physics");
        }
        studio_key(g, FW_KEY_ESCAPE);
        puts("Decal editor smoke passed");
        fw_game_exit(g, 0);
        break;
    }
}
// Opt-in, offscreen timings. Start and presentation are separate so driver work
// does not get charged to wardrobe assembly or catalog discovery.
static void measure(fw_game_t *g) {
    App *a = g->state;
    int step = a->clock;
    a->probeStart = SDL_GetTicksNS();
    if (step == 1 || step == 2) {
        a->screen = BROWSE;
        a->catalogScroll.offset = a->catalogScroll.target = step == 1 ? 0 : 1e6f;
    } else if (step <= 9) {
        a->screen = CLOSET;
        a->profile.value[OUTFIT] = (step - 3) % 6;
        preview(g);
        if (!a->avatars) {
            return fail(g, "outfit probe");
        }
        printf("outfit %d %.3f\n", a->profile.value[OUTFIT], (SDL_GetTicksNS() - a->probeStart) * 1e-6);
    } else if (step == 10) {
        leave(g);
        studio_open(g);
        if (!a->studio) {
            return fail(g, "studio probe");
        }
        printf("studio %d %.3f\n", a->studio->modelsCount, (SDL_GetTicksNS() - a->probeStart) * 1e-6);
    } else if (step == 11 || step == 32) {
        leave(g);
        a->bots = 11;
        a->profile.value[LOGO] = 1;
        for (int k = 0; k < a->total; k++) {
            if (!strcmp(a->items[k].id, getenv("LC_MEASURE"))) {
                start(g, k);
                break;
            }
        }
        if (a->screen != HOW || a->avatars != 12) {
            return fail(g, "practice probe");
        }
        printf("prepare %d %.3f\n", step, (SDL_GetTicksNS() - a->probeStart) * 1e-6);
    } else if (step == 53) {
        fw_game_exit(g, 0);
    }
}
static bool menu_click(fw_game_t *g, float x, float y) {
    App *a = g->state;
    return fw_game_click(g, x * a->scale + a->xoff, y * a->scale + a->yoff);
}
static void inspect_menu(fw_game_t *g) {
    App *a = g->state;
    bool ok = true;
    switch (a->clock) {
    case 1:
        break;
    case 2:
        ok = fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN,
                                                       .key = FW_MOUSE_LEFT,
                                                       .x = 640 * a->scale + a->xoff,
                                                       .y = 405 * a->scale + a->yoff}) &&
             fw_game_inject_input(
                 g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = FW_MOUSE_LEFT, .x = 1, .y = 1});
        break;
    case 3:
        ok = a->screen == HOME && menu_click(g, 640, 405);
        break;
    case 4:
        ok = a->screen == OPTIONS && menu_click(g, 350, 195);
        break;
    case 5:
        ok = a->profile.theme == 1 && fw_game_tap_key(g, FW_KEY_ESCAPE);
        break;
    case 6:
        ok = a->screen == HOME && menu_click(g, 640, 342);
        break;
    case 7:
        ok = a->screen == CLOSET && check_orbit(g, &a->previewView, 889, 270) && menu_click(g, 170, 110);
        break;
    case 8:
        ok = a->editing &&
             fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_TEXT, .text = "田🔥"}) &&
             fw_game_tap_key(g, FW_KEY_RETURN);
        break;
    case 9:
        ok = !a->editing && !strcmp(a->profile.name, "Player田🔥") && menu_click(g, 170, 110);
        break;
    case 10:
        ok = a->editing && fw_game_tap_key(g, FW_KEY_BACKSPACE) && fw_game_tap_key(g, FW_KEY_ESCAPE);
        break;
    case 11:
        ok = !a->editing && !strcmp(a->profile.name, "Player田🔥") && menu_click(g, 479, 45);
        break;
    case 12:
        if (a->screen != HOME) {
            return fail(g, "save name");
        }
        load(a);
        if (strcmp(a->profile.name, "Player田🔥") || a->profile.theme != 1) {
            return fail(g, "restore name and theme");
        }
        start(g, 0);
        break;
    case 13:
        ok = a->screen == HOW && menu_click(g, 1000, 655);
        break;
    case 14:
        ok = a->screen == COUNTDOWN && !a->round.held && !a->round.pressed &&
             fw_game_tap_key(g, FW_KEY_ESCAPE);
        break;
    case 15:
        ok = a->screen == PAUSED && fw_game_paused(g) && menu_click(g, 500, 383);
        break;
    case 16:
        ok = a->screen == OPTIONS && fw_game_paused(g) && fw_game_tap_key(g, FW_KEY_ESCAPE);
        break;
    case 17:
        ok = a->screen == PAUSED && menu_click(g, 500, 468);
        break;
    case 18:
        if (a->screen != HOME || fw_game_paused(g)) {
            return fail(g, "leave paused game");
        }
        if (!getenv("LC_ACTION_GAME")) {
            ok = menu_click(g, 640, 279);
            break;
        }
        for (int k = 0; k < a->total; k++) {
            if (!strcmp(getenv("LC_ACTION_GAME"), a->items[k].id)) {
                start(g, k);
                break;
            }
        }
        preparation_focus(a, true);
        fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_MOVE,
                                                  .x = 920 * a->scale + a->xoff,
                                                  .y = 360 * a->scale + a->yoff});
        ok =
            a->screen == HOW &&
            fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = FW_KEY_W}) &&
            fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = SDL_SCANCODE_LSHIFT}) &&
            fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = FW_KEY_W});
        break;
    case 19:
        if (a->screen == BROWSE) {
            ok = a->party && a->items[0].pool && menu_click(g, 192, 193);
            break;
        }
        ok = a->round.held == BOOST && a->round.pressed == BOOST && !a->round.released &&
             fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = SDL_SCANCODE_LSHIFT}) &&
             fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = FW_KEY_C}) &&
             fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN,
                                                       .key = FW_MOUSE_MIDDLE,
                                                       .x = 920 * a->scale + a->xoff,
                                                       .y = 360 * a->scale + a->yoff}) &&
             fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = FW_KEY_C});
        break;
    case 20:
        if (a->screen == BROWSE) {
            ok = !a->items[0].pool && menu_click(g, 1209, 59);
            break;
        }
        ok = a->round.held == GUARD && a->round.pressed == GUARD && a->round.released == BOOST &&
             fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP,
                                                       .key = FW_MOUSE_MIDDLE,
                                                       .x = 920 * a->scale + a->xoff,
                                                       .y = 360 * a->scale + a->yoff});
        break;
    case 21:
        ok = a->screen == BROWSE ? a->refreshUntil > a->clock && !a->items[0].pool
                                 : !a->round.held && !a->round.pressed && a->round.released == GUARD;
        if (ok) {
            fw_game_exit(g, 0);
        }
        break;
    default:
        ok = false;
    }
    if (!ok) {
        fail(g, "menu interaction");
    }
}
// Drive the public UI route into practice and through both opening sequences.
static bool effects_ready(App *a) {
    Item *i = current(a);
    if (!i || !a->localAudio || !i->effectCount) {
        return false;
    }
    for (int k = 0; k < i->effectCount; k++) {
        if (!a->effects[k] || a->audioAssets[k].state != LC_LOAD_READY) {
            return false;
        }
    }
    printf("Loaded %d cues for %s\n", i->effectCount, i->title);
    return true;
}
// A hit switches clips and resets jump height in Dawnstone. Move an
// otherwise stationary pose through the air and check both sides of the cut.
static bool check_momentum(App *a) {
    falls_clear(a);
    fw_vec3_t root = {0}, head = {0};
    for (int j = 0; j < 8; ++j) {
        LcScene *s = &a->scene;
        *s = (LcScene){0};
        ++a->round.tick;
        if (j < 2) {
            lc_actor(s, 0, (j - 1) * .1f, 1 + (j - 1) * .05f, 0, 0, "idle", 0);
        } else {
            lc_actor(s, 0, 0, 0, 0, 0, "stumble", 0);
            lc_fall(s, 0, (LcVec){0, 0, 2});
            lc_detach(s, 0, LC_HEAD, (LcVec){0, 3, 0});
        }
        falls_tick(a);
        if (j < 2) {
            continue;
        }
        const FallFrame *frame = &a->fallFrame;
        if (!frame->pose[0].count || !frame->limb[0].count || s->fragments != 1) {
            return false;
        }
        if (j == 2) {
            root = frame->pose[0].parts[0].position;
            head = frame->limb[0].parts[0].position;
        }
    }
    fw_vec3_t body = fw_sub(a->fallFrame.pose[0].parts[0].position, root);
    fw_vec3_t part = fw_sub(a->fallFrame.limb[0].parts[0].position, head);
    printf("Moving release: body %.3f %.3f %.3f, head %.3f %.3f %.3f\n", body.x, body.y, body.z, part.x,
           part.y, part.z);
    return root.y > 1 && body.x > .35f && part.x > .35f && body.y > .1f && part.y > body.y + .15f &&
           body.z > .09f && part.z > .09f;
}

// Reconstruct the horizontal orbit pivot, independent of camera angle.
static float camera_miss(const LcScene *s, float distance, float x, float z) {
    float radius = distance * cosf(s->pitch);
    return hypotf(s->eye.x + radius * sinf(s->yaw) - x, s->eye.z - radius * cosf(s->yaw) - z);
}

static int fixture_index(const App *a, const char *id) {
    for (int i = 0; i < a->total; ++i) {
        if (!strcmp(a->items[i].id, id)) {
            return i;
        }
    }
    return -1;
}
static void inspect_flow(fw_game_t *g) {
    static LcSandTracks drag[3];
    App *a = g->state;
    if (a->screen == LIVE) {
        drag[a->roundTicks % 3] = a->scene.bodyTracks;
    }
    LcRound *r = &a->round;
    bool ok = true;
    switch (a->clock) {
    case 1:
        // Exercise a nonfatal arm hit with the isolated practice RNG.
        a->seed = 8;
        break;
    case 2:
        ok = menu_click(g, 640, 342);
        break;
    case 3:
        ok = a->screen == CLOSET && menu_click(g, 259, 173);
        break;
    case 4:
        ok = a->wardrobe == 1 && menu_click(g, 282, 293);
        break;
    case 5:
        ok = a->profile.value[SKIN] == 3 && menu_click(g, 435, 176);
        break;
    case 6:
        ok = a->wardrobe == 2 && menu_click(g, 261, 238);
        break;
    case 7:
        ok = a->profile.value[METAL1] == 2 && menu_click(g, 470, 45);
        break;
    case 8:
        ok = a->screen == HOME && menu_click(g, 640, 215);
        a->catalogScroll.offset = a->catalogScroll.target = fixture_index(a, "dawnstone_keep") / 2 * 155;
        break;
    case 9: {
        int slot = fixture_index(a, "dawnstone_keep");
        ok = a->screen == BROWSE && slot >= 0 &&
             menu_click(g, 122 + slot % 2 * 592, 190 + slot / 2 * 155 - a->catalogScroll.offset);
        break;
    }
    case 10:
        ok = a->screen == HOW && effects_ready(a) && r->count == 4 && menu_click(g, 1140, 58);
        break;
    case 11:
        ok =
            a->screen == HOW && r->practice && r->count == 5 && a->avatars == 5 && menu_click(g, 1000, 655);
        break;
    case 12:
        ok = a->screen == COUNTDOWN && a->intro && !r->tick && !r->held;
        break;
    case 13:
        ok = a->speech && a->pendingCount == 3;
        a->prep.flow.age = 6;
        break;
    case 14:
        a->prep.flow.age = 8;
        break;
    case 15:
        ok = a->intro && menu_click(g, 1140, 650);
        break;
    case 16:
        ok = a->timer <= 3 * RATE && !r->tick;
        break;
    case 17:
        ok = !a->intro && a->screen == COUNTDOWN && !a->speech && !a->pendingCount;
        if (a->intro) {
            preparation_vote(g);
        }
        a->prep.flow.age = a->prep.flow.go_at - .5f / RATE;
        break;
    case 18:
        ok = a->screen == LIVE && !r->tick && !r->practice;
        break;
    case 19:
        ok = a->speech && a->pendingCount == 1;
        // This seed puts cover on the centre line. Cross the barrier, then
        // run left into the open to trigger the first armed laser.
        input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_P});
        if (!a->showStatus) {
            return fail(g, "race status panel");
        }
        r->held = BOOST;
        if (getenv("LC_WIND")) {
            r->pressed = SPRINT;
        }
        break;
    default:
        if (getenv("LC_WIND")) {
            if (a->clock == 37 &&
                (!(a->scene.windTrails & 1) || !a->windAtlas || !fw_particles_count(g->level))) {
                return fail(g, "tackle particles");
            }
            if (a->clock == 51) {
                r->aimX = 1.22f;
            }
            if (a->clock == 78) {
                if (!check_momentum(a)) {
                    return fail(g, "moving release");
                }
                puts("Tackle wind and moving release passed");
                fw_game_exit(g, 0);
            }
            break;
        }
        if (a->script == 0) {
            if (r->tick == 94) {
                r->held = BOOST | LEFT;
            }
            if (a->clock > 320) {
                return fail(g, "no physical fall");
            }
            if (!a->fallFrame.pose[0].count) {
                break;
            }
            if (a->pendingCount || !(a->scene.falling & 1) || !a->fallTrack ||
                !fw_ragdoll_snapshot_valid(&a->fallFrame.pose[0])) {
                return fail(g, "fall snapshot");
            }
            if (!a->scene.hidden[0] || !a->scene.fragments || !*a->scene.vitalityLabel ||
                !fw_ragdoll_snapshot_valid(&a->fallFrame.limb[0])) {
                return fail(g, "wounded runner");
            }
            a->script = 1;
            r->held = 0;
        } else if (a->script < 9) {
            // Let the limb land and leave its full trail before cutting to replay.
            if (r->tick % 9 == 0) {
                a->script++;
            }
        } else if (a->script == 9) {
            bool blood = !getenv("LC_NO_BLOOD");
            if (!a->scene.sand.sequence || !a->scene.bodyTracks.sequence) {
                return fail(g, "missing footprints or physical drag marks");
            }
            if (!landing_pools(&a->scene.marks) || blood != !!a->blood ||
                fw_decals_count(g->level) != (blood ? a->scene.marks.sequence : 0)) {
                return fail(g, "live stain count");
            }
            lc_highlight(r, 0, "Recorded fall", 100);
            lc_win(r, 0);
            a->script++;
        } else if (a->script == 10) {
            if (a->screen != PLAYBACK || !a->best.falls) {
                return fail(g, "missing recorded falls");
            }
            a->frame = a->best.frame_count - 3;
            a->script++;
        } else if (a->script == 11) {
            if (!a->fallFrame.pose[0].count || !a->scene.hidden[0] || !a->scene.fragments ||
                !fw_ragdoll_snapshot_valid(&a->fallFrame.limb[0]) ||
                memcmp(a->fallFrame.limb, a->best.falls[a->frame - 1].limb, sizeof a->fallFrame.limb)) {
                return fail(g, "missing replay pose or detached limb");
            }
            if (!a->scene.bodyTracks.sequence ||
                memcmp(&a->scene.bodyTracks, &drag[(a->best.tick - 2) % 3], sizeof(LcSandTracks))) {
                return fail(g, "replayed sand contacts");
            }
            // Dawnstone keeps its seven-metre orbit. A sampled frame must
            // follow the prior solved torso, including on an out-of-order seek.
            if (a->frame < 2 || !a->best.falls[a->frame - 2].pose[0].count) {
                return fail(g, "missing prior torso in replay");
            }
            fw_vec3_t hips = a->best.falls[a->frame - 2].pose[0].parts[0].position;
            LcVec runner = a->scene.actor[0].at;
            if (hypotf(runner.x - hips.x, runner.z - hips.z) > .001f ||
                camera_miss(&a->scene, 7.f, hips.x, hips.z) > .001f) {
                return fail(g, "recorded course camera lost the falling runner");
            }
            if (!landing_pools(&a->scene.marks) ||
                fw_decals_count(g->level) != (a->blood ? a->scene.marks.sequence : 0)) {
                return fail(g, "replayed stain count");
            }
            a->frame = 0;
            a->script++;
        } else if (a->script == 12) {
            if (fw_decals_count(g->level) || a->scene.marks.sequence) {
                return fail(g, "rewind retained later stains");
            }
            leave(g);
            int tap = fixture_index(a, "quick_tap");
            if (tap < 0) {
                return fail(g, "missing tap fixture");
            }
            start(g, tap);
            a->script++;
        } else if (a->script == 13) {
            if (a->screen != HOW || !effects_ready(a) ||
                current(a)->game->cinematic.policy != LC_FIRST_PER_SESSION) {
                return fail(g, "tap preview");
            }
            countdown(g);
            a->script++;
        } else if (a->script == 14) {
            if (!a->intro || !a->scene.orthoHeight) {
                return fail(g, "tap intro");
            }
            a->prep.flow.age = 5;
            a->script++;
        } else {
            puts("Practice, openings and fall playback passed");
            fw_game_exit(g, 0);
        }
    }
    if (!ok) {
        printf("Practice timer=%u, intro=%d, voice=%d, pending=%u\n", (unsigned)a->timer, a->intro,
               a->speech != 0, a->pendingCount);
        fail(g, "practice controls");
    }
}
static bool check_fall_camera(fw_game_t *g) {
    App *a = g->state;
    playground_start(g, 0);
    LcRound *r = &a->round;
    LcScene *s = &a->scene;
    r->firstPerson = true;
    r->held = BOOST;
    r->pressed = SPRINT;
    for (unsigned i = 0; i < 8; ++i) {
        sample_round(a);
        falls_tick(a);
    }
    if (!(s->hiddenActors & 1)) {
        return false;
    }
    r->held = 0;
    r->fallRequested = true;
    sample_round(a);
    falls_tick(a);
    float start = s->actor[0].at.z;
    float distance = lc_camera_profile(LC_CHASE).distance;
    for (unsigned i = 0; i < RATE; ++i) {
        const fw_ragdoll_snapshot_t *pose = &a->fallFrame.pose[0];
        if (!pose->count) {
            return false;
        }
        fw_vec3_t hips = pose->parts[0].position;
        r->aimX = .01f * i;
        r->aimY = i == 24 ? 1.4f : 0;
        sample_round(a);
        if ((s->hiddenActors & 1) || camera_miss(s, distance, hips.x, hips.z) > .001f ||
            fabsf(s->yaw - r->aimX) > .001f || s->eye.y < .119f) {
            return false;
        }
        LcVec at = s->actor[0].at;
        if (hypotf(hips.x - at.x, hips.z - at.z) > .001f) {
            return false;
        }
        falls_tick(a);
    }
    fw_vec3_t landed = a->fallFrame.pose[0].parts[0].position;
    float travelled = fabsf(landed.z - start);
    r->pressed = ACTION;
    for (unsigned i = 0; i < (unsigned)ceilf(LC_RECOVERY_SECONDS * RATE) + 2; ++i) {
        sample_round(a);
        falls_tick(a);
        if (hypotf(s->actor[0].at.x - landed.x, s->actor[0].at.z - landed.z) > .001f ||
            (i == RATE / 2 && camera_miss(s, distance, landed.x, landed.z) > .001f)) {
            return false;
        }
    }
    printf("Player and camera followed %.2f m and recovered at the landing point\n", travelled);
    return travelled > .4f && (s->hiddenActors & 1) && !s->falling;
}

static void inspect_playground(fw_game_t *g) {
    App *a = g->state;
    Studio *s = a->studio;
    LcRound *r = &a->round;
    switch (a->clock) {
    case 1:
        studio_key(g, FW_KEY_F6);
        break;
    case 2:
        if (!s || !studio_click(g, ST_COLLISIONS, 0)) {
            return fail(g, "enable collision preview");
        }
        break;
    case 3:
        if (!s || !s->shapeCount || s->attached != s->actor.form->count || s->dolls.world || s->falling) {
            return fail(g, "preview shapes without simulation");
        }
        if (!studio_click(g, ST_SEEK, 0)) {
            return fail(g, "scrub collider preview");
        }
        break;
    case 5:
        if (!s || !s->shapeCount || s->playing || !studio_click(g, ST_PLAYGROUND, 0)) {
            return fail(g, "open Playground");
        }
        break;
    case 6:
        if (getenv("LC_FIXED_TOOL")) {
            if (!in_playground(a) || studio_click(g, PG_VIEW, 0) || studio_click(g, PG_LASER, 0) ||
                studio_click(g, PG_FALL, 0)) {
                return fail(g, "fixed tool exposed unavailable controls");
            }
            fw_vec3_t pixel;
            if (!fw_view_project(&a->lab.camera, fw_vec3(0, 1.04f, 0), &pixel)) {
                return fail(g, "project tool torso");
            }
            fw_game_event_t press = {.type = FW_GAME_POINTER_DOWN,
                                     .button = 1,
                                     .action = KEY_PRIMARY,
                                     .x = pixel.x,
                                     .y = pixel.y};
            input(g, &press);
            if (!r->hit.valid || r->hit.player || r->hit.region != LC_REGION_COUNT || r->laser.hit ||
                r->pressed) {
                return fail(g, "ordinary Studio torso pick");
            }
            puts("Fixed Studio tool passed");
            fw_game_exit(g, 0);
            return;
        }
        if (!in_playground(a) || r->count != 1 || a->avatars != 1 || !a->scene.floorMarks ||
            !a->scene.actor[0].scale || !studio_click(g, PG_FALL, 0)) {
            return fail(g, "solo floor");
        }
        if (!(current(a)->studioTools & TOOL_LEGACY) && (!r->fallRequested || (r->pressed & RECALL))) {
            return fail(g, "Studio fall shared an item binding");
        }
        break;
    case 8:
        if (!a->scene.falling || !a->fallFrame.pose[0].count || !studio_click(g, PG_RESET, 0)) {
            return fail(g, "solo ragdoll");
        }
        break;
    case 10:
        if (a->scene.falling || !studio_click(g, PG_MORE, 0)) {
            return fail(g, "add bot");
        }
        break;
    case 12:
        if (a->avatars != 2 || r->count != 2 || !a->scene.actor[1].scale || !studio_click(g, PG_MORE, 0)) {
            return fail(g, "bot roster");
        }
        break;
    case 15: {
        if (a->avatars != 3 || !studio_click(g, PG_LASER, 0)) {
            return fail(g, "arm Playground laser");
        }
        fw_vec3_t pixel;
        if (!fw_view_project(&a->lab.camera, fw_vec3(0, 1.6f, 0), &pixel)) {
            return fail(g, "project head");
        }
        studio_click_at(g, (pixel.x - a->xoff) / a->scale, (pixel.y - a->yoff) / a->scale);
        if (!r->laser.hit || r->laser.player || r->laser.region != LC_HEAD) {
            return fail(g, "pick Playground skin");
        }
        break;
    }
    case 18:
        if (r->laser.hit || !(a->scene.falling & 1) || a->scene.hidden[0] != (1u << LC_HEAD) ||
            !a->fallFrame.pose[0].count || !a->fallFrame.limb[0].count || !a->scene.marks.sequence) {
            return fail(g, "Playground physics");
        }
        break;
    case 23:
        if (!studio_click(g, PG_LESS, 0)) {
            return fail(g, "remove bot");
        }
        break;
    case 24:
        if (!studio_click(g, PG_VIEW, 0)) {
            return fail(g, "toggle first person");
        }
        break;
    case 25:
        if (a->avatars != 2 || a->scene.fragments || a->scene.marks.sequence || a->markSequence ||
            a->scene.hiddenActors != 1 || !studio_click(g, PG_BACK, 0)) {
            return fail(g, "back to Studio");
        }
        break;
    case 27:
        if (!s || !s->shapeCount || s->time <= 0 || a->avatars != 1 || !studio_click(g, ST_PLAYGROUND, 0)) {
            return fail(g, "restore Studio");
        }
        break;
    case 29:
        if (!fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = FW_KEY_W}) ||
            !fw_game_inject_input(g,
                                  (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = SDL_SCANCODE_LSHIFT})) {
            return fail(g, "Playground movement input");
        }
        break;
    case 34:
        if (strcmp(a->scene.actor[0].clip, "tackle") || a->scene.actor[0].at.z >= 0 ||
            !fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = FW_KEY_W}) ||
            !fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = SDL_SCANCODE_LSHIFT})) {
            return fail(g, "Playground tackle");
        }
        break;
    case 55:
        if (!(a->scene.falling & 2) || !a->fallFrame.pose[1].count) {
            return fail(g, "Playground bot collision");
        }
        if (camera_miss(&a->scene, lc_camera_profile(LC_CHASE).distance, a->scene.actor[0].at.x,
                        a->scene.actor[0].at.z) > .001f ||
            !check_fall_camera(g)) {
            return fail(g, "follow local torso and recover");
        }
        studio_key(g, FW_KEY_ESCAPE);
        break;
    case 57:
        if (!s || !studio_click(g, ST_BACK, 0) || a->screen != HOME) {
            return fail(g, "leave Studio");
        }
        puts("Playground smoke passed");
        fw_game_exit(g, 0);
        break;
    }
}

// A deterministic, composed frame for comparing a port with its reference.
// Use the normal session and countdown. Only the requested live tick is saved.
static unsigned review_tick(void) {
    const char *tick = getenv("LC_REVIEW_TICK");
    return tick ? (unsigned)lc_clamp(atoi(tick), 1, 36000) : 60;
}
// Optional comma-separated tick:held[:dx:dy:wheel] commands for offscreen comparison.
static void review_input(fw_game_t *g) {
    App *a = g->state;
    LcRound *r = &a->round;
    // Route physical letter events through the host. Uppercase is down,
    // lowercase is up. These exercise real game bindings, including releases.
    for (const char *p = getenv("LC_REVIEW_KEYS"); p && *p;) {
        unsigned at;
        char key;
        if (sscanf(p, "%u:%c", &at, &key) == 2 && at == r->tick) {
            bool up = key >= 'a' && key <= 'z';
            if (up || (key >= 'A' && key <= 'Z')) {
                input(g, &(fw_game_event_t){.type = up ? FW_GAME_KEY_UP : FW_GAME_KEY_DOWN,
                                            .key = FW_KEY_A + key - (up ? 'a' : 'A')});
            }
        }
        p = strchr(p, ',');
        if (p) {
            ++p;
        }
    }
    const char *step = getenv("LC_REVIEW_STEPS");
    while (step && *step) {
        unsigned tick = 0, held = 0;
        float x = 0, y = 0, wheel = 0;
        if (sscanf(step, "%u:%u:%f:%f:%f", &tick, &held, &x, &y, &wheel) >= 2 && tick == r->tick &&
            isfinite(x) && isfinite(y) && isfinite(wheel)) {
            r->pressed |= held & ~r->held;
            r->released |= r->held & ~held;
            r->held = held;
            r->pointer.dx = x;
            r->pointer.dy = y;
            r->pointer.wheel = wheel;
        }
        step = strchr(step, ',');
        if (step) {
            step++;
        }
    }
    if (getenv("LC_REVIEW_ACTION") && !(r->tick % 12)) {
        r->pressed |= ACTION;
    }
}
static int review_hover_ticks(void) {
    const char *ticks = getenv("LC_REVIEW_HOVER");
    return ticks ? lc_clamp(atoi(ticks), 0, 120) : 0;
}

static void review_game(fw_game_t *g, const char *id) {
    App *a = g->state;
    if (getenv("LC_REVIEW_THEME")) {
        a->profile.theme = lc_clamp(atoi(getenv("LC_REVIEW_THEME")), 0, 7);
    }
    if (getenv("LC_REVIEW_CATALOG")) {
        if (a->clock == 1) {
            a->screen = BROWSE;
        }
        if (a->clock == 2) {
            studio_key(g, FW_KEY_END);
        }
        if (a->clock == 3) {
            if (a->catalogFocus != a->total - 1 || a->catalogScroll.limit - a->catalogScroll.offset > 8) {
                return fail(g, "catalog End");
            }
            studio_key(g, FW_KEY_HOME);
            if (a->catalogFocus || a->catalogScroll.offset) {
                return fail(g, "catalog Home");
            }
            a->catalogScroll.offset = a->catalogScroll.target =
                lc_clamp(atoi(getenv("LC_REVIEW_CATALOG")), 0, a->catalogScroll.limit);
        }
        if (a->clock >= 4 && a->clock < 7 && getenv("LC_REVIEW_REFOCUS")) {
            static const uint8_t empty[192 * 108 * COVER_SLOTS];
            if (!fw_renderer_update_ui_artwork(g->renderer, 0, 0, 192, 108 * COVER_SLOTS, empty,
                                               sizeof empty)) {
                return fail(g, "clear covers");
            }
            input(g, &(fw_game_event_t){.type = FW_GAME_FOCUS_LOST});
            return;
        }
        if (a->clock >= 5) {
            fw_game_exit(g, 0);
        }
        return;
    }
    if (a->clock == 1) {
        int k = 0;
        while (k < a->total && strcmp(a->items[k].id, id)) {
            ++k;
        }
        if (k == a->total) {
            return fail(g, "unknown review game");
        }
        Item *item = a->items + k;
        a->bots = lc_clamp(getenv("LC_BOTS") ? atoi(getenv("LC_BOTS")) : 5, item->min - 1, item->max - 1);
        uint64_t startNs = SDL_GetTicksNS();
        start(g, k);
        if (getenv("LC_REVIEW_PROFILE")) {
            printf("activation %.3f workers %d\n", (SDL_GetTicksNS() - startNs) * 1e-6,
                   fw_game_physics_threaded(g));
        }
        if (a->screen != HOW) {
            return fail(g, "review activation");
        }
        for (const char *p = getenv("LC_REVIEW_OPTIONS"); p && *p;) {
            unsigned id = 0;
            int value = 0;
            if (sscanf(p, "%u:%d", &id, &value) != 2) {
                return fail(g, "review option");
            }
            preparation_action(g, id, value);
            p = strchr(p, ',');
            if (p) {
                p++;
            }
        }
    } else if (a->screen == HOW) {
        if (getenv("LC_REVIEW_AUDIO") && !effects_ready(a)) {
            return fail(g, "review audio");
        }
        if (getenv("LC_REVIEW_PRACTICE")) {
            if (getenv("LC_REVIEW_STEPS")) {
                if (a->clock == 2) {
                    preparation_focus(a, true);
                }
                if (a->round.tick >= review_tick()) {
                    fw_game_exit(g, 0);
                } else if (a->clock > (int)review_tick() + 90) {
                    fail(g, "practice tick unavailable");
                } else {
                    review_input(g);
                }
            } else if (a->clock > 5) {
                fw_game_exit(g, 0);
            }
            return;
        }
        countdown(g);
        if (getenv("LC_REVIEW_INTRO")) {
            if (!a->intro || review_tick() >= a->prep.flow.cinematic_end * RATE) {
                return fail(g, "requested tick outside cinematic");
            }
            a->prep.flow.age = (review_tick() - .5f) / RATE;
            return;
        }
        if (a->intro) {
            preparation_vote(g);
        }
        if (getenv("LC_REVIEW_COUNTDOWN")) {
            a->prep.flow.age =
                a->prep.flow.countdown_start + 3.3 - lc_clamp(atoi(getenv("LC_REVIEW_COUNTDOWN")), 1, 3);
            return;
        }
        a->prep.flow.age = a->prep.flow.go_at - .5f / RATE;
        if (getenv("LC_REVIEW_HOLD")) {
            char key = getenv("LC_REVIEW_HOLD")[0];
            if (key >= 'A' && key <= 'Z') {
                studio_key(g, FW_KEY_A + key - 'A');
            }
        }
    } else if (getenv("LC_REVIEW_COUNTDOWN") && a->screen == COUNTDOWN) {
        fw_game_exit(g, 0);
    } else if (getenv("LC_REVIEW_INTRO") && a->screen == COUNTDOWN) {
        fw_game_exit(g, 0);
    } else if (getenv("LC_REVIEW_PAUSE") && a->screen == PAUSED) {
        if (a->script++ >= review_hover_ticks()) {
            fw_game_exit(g, 0);
        }
    } else if (getenv("LC_REVIEW_RESULT") && a->screen == PLAYBACK) {
        a->screen = RESULT;
    } else if (getenv("LC_REVIEW_RESULT") && a->screen == RESULT) {
        fw_game_exit(g, 0);
    } else if (a->screen == LIVE) {
        if (a->round.tick >= review_tick()) {
            if (getenv("LC_REVIEW_PAUSE")) {
                pause_game(g, true);
                a->script = 0;
                if (review_hover_ticks()) {
                    input(g, &(fw_game_event_t){.type = FW_GAME_POINTER_MOVE,
                                                .x = a->xoff + 535 * a->scale,
                                                .y = a->yoff + 300 * a->scale});
                }
                return;
            }
            fw_game_exit(g, 0);
            return;
        }
        // Optional rules-only fast forward for late board states. Leave the
        // last step to the normal capture path. Do not use for physics shots.
        if (getenv("LC_REVIEW_FAST")) {
            unsigned goal = review_tick();
            while (a->round.tick + 1 < goal && a->round.winner == -1) {
                review_input(g);
                sample_round(a);
            }
        }
        review_input(g);
    } else if (a->screen != COUNTDOWN || a->clock > 600) {
        fail(g, "review frame unavailable");
    }
}
static void inspect(fw_game_t *g) {
    if (getenv("LC_REVIEW_GAME")) {
        return review_game(g, getenv("LC_REVIEW_GAME"));
    }
    const char *probe = getenv("LC_SKIN_TEST");
    if (probe) {
        static FallFrame pausedFall;
        static unsigned pausedTick;
        App *a = g->state;
        LcRound *r = &a->round;
        if (a->clock == 1) {
            a->bots = 1;
            int i = 0;
            while (i < a->total && strcmp(a->items[i].id, probe)) {
                i++;
            }
            if (i == a->total) {
                return fail(g, "missing pick fixture");
            }
            start(g, i);
            if (a->screen != HOW) {
                return fail(g, "start pick fixture");
            }
        }
        if (a->clock == 2 && getenv("LC_TAP_TEST")) {
            // This sound is optional: exercise entry no longer waits for its
            // decode. Await the resource before testing delayed cue delivery.
            static unsigned loading;
            const LcAudioAsset *tap = lc_audio_asset(&a->prep.context, "tap");
            if (tap && tap->state == LC_LOAD_PENDING && ++loading < 600) {
                --a->clock;
                return;
            }
            if (!tap || tap->state != LC_LOAD_READY) {
                return fail(g, "shared tap preparation");
            }
            lc_cue(&a->scene.audio, "tap", LC_EFFECT, 1.f / RATE);
            submit_cues(a);
            if (a->pendingCount != 1 || !a->effects[a->pending[0].slot] || a->scene.audio.count) {
                return fail(g, "shared delayed tap");
            }
        }
        if (a->clock == 4) {
            if (getenv("LC_TAP_TEST") && a->pendingCount) {
                return fail(g, "delayed tap repeated");
            }
            fw_view_t v = fw_game_play_view(g, fw_game_alpha(g));
            fw_vec3_t pixel;
            if (!fw_view_project(&v, fw_vec3(0, 1.04f, 0), &pixel)) {
                return fail(g, "project torso");
            }
            LcRect viewport = a->prep.viewport;
            pixel.x = a->xoff + (viewport.x + pixel.x / v.viewport.width * viewport.w) * a->scale;
            pixel.y = a->yoff + (viewport.y + pixel.y / v.viewport.height * viewport.h) * a->scale;
            fw_game_event_t e = {.x = pixel.x,
                                 .y = pixel.y,
                                 .type = FW_GAME_POINTER_MOVE,
                                 .action = KEY_PRIMARY,
                                 .button = 1};
            input(g, &e);
            if (r->hit.valid) {
                return fail(g, "motion picked skin");
            }
            e.type = FW_GAME_POINTER_DOWN;
            input(g, &e);
            if (!r->hit.valid || r->hit.player || r->hit.region != LC_REGION_COUNT || r->laser.hit ||
                r->hit.direction.z > -.5f || r->pressed) {
                return fail(g, "torso should block rear actor");
            }
            e.type = FW_GAME_POINTER_UP;
            input(g, &e);
        }
        if (a->clock == 6) {
            if (r->hit.valid || a->scene.falling != 1) {
                return fail(g, "consume one pick");
            }
            preparation_focus(a, false);
            pausedFall = a->fallFrame;
            pausedTick = r->tick;
        }
        if (a->clock == 8) {
            if (r->tick != pausedTick || memcmp(&pausedFall, &a->fallFrame, sizeof pausedFall)) {
                return fail(g, "unfocused practice physics advanced");
            }
            preparation_focus(a, true);
        }
        if (a->clock == 10) {
            if (r->tick <= pausedTick || !memcmp(&pausedFall, &a->fallFrame, sizeof pausedFall)) {
                return fail(g, "practice physics did not resume");
            }
            puts("Practice skin hit passed; focus pauses and resumes physics");
            fw_game_exit(g, 0);
        }
        return;
    }
    if (getenv("LC_PLAYGROUND")) {
        return inspect_playground(g);
    }
    if (getenv("LC_FLOW") || getenv("LC_WIND")) {
        return inspect_flow(g);
    }
    if (getenv("LC_MENU_TEST")) {
        return inspect_menu(g);
    }
    if (((App *)g->state)->measuring) {
        return measure(g);
    }
    if (getenv("LC_STANDUP")) {
        return inspect_standup(g);
    }
    if (getenv("LC_LASER")) {
        return inspect_laser(g);
    }
    if (getenv("LC_DECALS")) {
        inspect_decals(g);
        return;
    }
    if (getenv("LC_FACES")) {
        inspect_faces(g);
        return;
    }
    if (getenv("LC_STUDIO")) {
        inspect_studio(g);
        return;
    }
    App *a = g->state;
    if (a->clock > 1 && getenv("LC_COVER")) {
        fw_game_exit(g, 0);
        return;
    }
    if (getenv("LC_TUTORIAL_VIEW")) {
        if (a->clock == 1) {
            for (int k = 0; k < a->total; ++k) {
                if (!strcmp(a->items[k].id, getenv("LC_TUTORIAL_VIEW"))) {
                    start(g, k);
                    a->profile.theme = getenv("LC_VIEW_THEME") ? atoi(getenv("LC_VIEW_THEME")) : 0;
                    return;
                }
            }
            return fail(g, "tutorial gallery game");
        }
        if (a->clock == 3) {
            Item *i = current(a);
            if (!a->prep.viewportShader) {
                return fail(g, "embedded practice shader");
            }
            for (unsigned k = 0; k < i->imageCount; ++k) {
                if (!i->pregameAtlas || i->imageAspect[k] <= 0) {
                    return fail(g, "tutorial image atlas");
                }
            }
            if (getenv("LC_TUTORIAL_SCROLL")) {
                fw_ui_scroll_t *s = &a->prep.guideScroll;
                if (s->limit > 0) {
                    input(g, &(fw_game_event_t){.type = FW_GAME_POINTER_WHEEL,
                                                .x = a->xoff + 160 * a->scale,
                                                .y = a->yoff + 280 * a->scale,
                                                .dy = -1000});
                    if (s->target != s->limit) {
                        return fail(g, "tutorial wheel");
                    }
                    fw_ui_scroll_reveal(s, s->limit, s->view.h);
                }
            }
        }
        if (a->clock == 6) {
            puts("Illustrated tutorial viewport passed");
            fw_game_exit(g, 0);
        }
        return;
    }
    if (getenv("LC_GAME_VIEW")) {
        if (a->clock == 1) {
            for (int i = 0; i < a->total; i++) {
                if (strcmp(a->items[i].id, getenv("LC_GAME_VIEW"))) {
                    continue;
                }
                int requested = getenv("LC_VIEW_BOTS") ? atoi(getenv("LC_VIEW_BOTS")) : 5;
                a->bots = lc_clamp(requested, a->items[i].min - 1, a->items[i].max - 1);
                start(g, i);
                if (a->screen != HOW) {
                    break;
                }
                a->screen = LIVE;
                a->round.practice = false;
                return;
            }
            return fail(g, "missing game for gallery");
        }
        LcRound *r = &a->round;
        if (a->clock > 65 || a->screen != LIVE || r->winner != -1) {
            return fw_game_exit(g, 0);
        }
        // Advance the real fixed-step rules between rendered samples.
        for (int k = 1; k < 60 && r->winner == -1; k++) {
            r->held = 0;
            r->pressed = (r->tick % 12 == 0) ? ACTION : 0;
            current(a)->game->step(a->state, r);
            r->tick++;
            r->time = r->tick * r->dt;
        }
        r->pressed = 0;
        return;
    }
    if (getenv("LC_CAP")) {
        int i = a->clock - 1;
        if (i >= 6) {
            return fw_game_exit(g, 0);
        }
        a->screen = CLOSET;
        a->profile.value[BODY] = i / 3;
        a->profile.value[HAT] = 2;
        a->profile.value[HAIR] = 0;
        a->previewView =
            (Orbit){.zoom = .38f, .y = .57f, .yaw = (float[]){.42f, 1.44f, 2.86f}[i % 3], .pitch = -.12f};
        preview(g);
        if (!a->avatars || !a->avatar[0].model) {
            fail(g, "cap fit");
        }
        return;
    }
    if (getenv("LC_FITTING")) {
        int i = a->clock - 1;
        if (i >= limits[MOUSTACHE] + limits[BEARD]) {
            fw_game_exit(g, 0);
            return;
        }
        a->screen = CLOSET;
        a->profile.value[HAT] = i == 0 ? 3 : i == 1 ? 1 : 4;
        a->profile.value[MOUSTACHE] = i >= 2 && i <= limits[MOUSTACHE] ? i - 1 : 0;
        a->profile.value[BEARD] = i > limits[MOUSTACHE] ? i - limits[MOUSTACHE] : 0;
        a->profile.value[BODY] = atoi(getenv("LC_FITTING")) == 2;
        a->profile.value[HAIR] = 0;
        a->previewView = (Orbit){.zoom = .38f, .y = .57f, .yaw = .17f};
        preview(g);
        if (!a->avatars || !a->avatar[0].model) {
            fail(g, "wardrobe fitting");
        }
        return;
    }
    if (getenv("LC_THEMES")) {
        if (!a->menuArt || !a->uiClick[0] || !a->uiHover[0] || !a->uiClick[1] || !a->uiHover[1]) {
            return fail(g, "theme artwork or interaction sounds");
        }
        // The previous overlay must have selected the right sheet, including
        // both returns to the shared background after a theme switch.
        static const unsigned expected[] = {0, 0, 0, 1, 0, 0, 2, 0};
        if (a->clock >= 2 && a->clock <= 9 && a->boundAtlas != a->menuSheets[expected[a->clock - 2]]) {
            return fail(g, "wrong menu wallpaper");
        }
        if (a->clock > 8) {
            fw_game_exit(g, 0);
            return;
        }
        a->profile.theme = a->clock - 1;
        if (a->clock == 2 || a->clock == 4) {
            fw_game_event_t e = {
                .type = FW_GAME_POINTER_MOVE, .x = a->xoff + 640 * a->scale, .y = a->yoff + 215 * a->scale};
            input(g, &e);
            fw_audio_playback_t once = a->hoverVoice;
            input(g, &e);
            if (!once || once != a->hoverVoice || !a->hoverControl ||
                (a->clock == 4 && a->nextHover != a->clock + 6)) {
                return fail(g, "menu hover onset or debounce");
            }
            e.x = e.y = 1;
            input(g, &e);
        }
        a->mouseX = 723;
        a->mouseY = 183;
        return;
    }
    if (getenv("LC_LOOKS")) {
        if (a->clock <= 12) {
            a->screen = CLOSET;
            a->profile.value[OUTFIT] = (a->clock - 1) % 6;
            a->profile.value[BODY] = (a->clock - 1) / 6;
            preview(g);
            if (!a->avatars) {
                fail(g, "missing preview");
            }
        } else if (a->clock <= 20) {
            a->screen = OPTIONS;
            a->profile.theme = a->clock - 13;
        } else {
            fw_game_exit(g, 0);
        }
        return;
    }
    if (a->clock == 2) {
        a->screen = CLOSET;
        a->profile.value[LOGO] = 3;
        preview(g);
    }
    if (a->clock == 3) {
        a->profile.value[OUTFIT] = 1;
        preview(g);
    }
    if (a->clock == 4) {
        a->screen = OPTIONS;
        a->profile.theme = 6;
    }
    if (a->clock == 5) {
        a->screen = BROWSE;
        a->profile.theme = 0;
    }
    if (a->clock >= 6 && a->clock < 6 + 2 * a->total) {
        int k = (a->clock - 6) / 2;
        if (!(a->clock % 2)) {
            a->profile.value[OUTFIT] = 0;
            int requested = getenv("LC_VIEW_BOTS") ? atoi(getenv("LC_VIEW_BOTS")) : 1;
            a->bots = lc_clamp(requested, a->items[k].min - 1, a->items[k].max - 1);
            start(g, k);
            if (a->screen != HOW) {
                fail(g, "game unavailable");
                return;
            }
            printf("Practice %s\n", current(a)->id);
        } else {
            a->screen = LIVE;
            a->round.practice = false;
            a->round.pressed = ACTION;
            a->round.held = ACTION;
        }
    }
    if (a->clock == 6 + 2 * a->total) {
        for (int i = 0; i < a->total; i++) {
            if (activate(a, i) && current(a)->game->preview) {
                a->screen = CLOSET;
                a->preview = i;
                preview(g);
                return;
            }
        }
    }
    if (a->clock == 7 + 2 * a->total && a->total) {
        a->profile.theme = 3;
        a->mouseX = 193;
        a->mouseY = 205;
        a->screen = RESULT;
        a->round.winner = 0;
        a->round.badges = 1;
        a->wins[0] = 1;
        return;
    }
    if (a->clock >= 8 + 2 * a->total) {
        fw_game_exit(g, 0);
    }
}
// Exercise the solver without a renderer, including a cut in flight, recovery
// while parts remain on the floor, a second fall and retirement of the debris.
static bool check_separation(App *a) {
    Studio *s = a->studio;
    Ragdolls *d = &s->dolls;
    Doll *body = &s->actor;
    const fw_rig_t *rig = a->avatar->rig;
    LcScene *scene = &a->scene;
    *scene = (LcScene){.bloodyCuts = true};
    fw_pose_t *pose =
        fw_pose_sample(rig, (fw_model_instance_t){.scale = 1, .position = {0, 1, 0}}, s->scratch);
    lc_fall(scene, 0, (LcVec){1, 1, 0});
    if (!pose || !doll_change(d, body, rig, 0, scene, pose, NULL, s->scratch)) {
        return false;
    }
    dolls_step(d, scene, 1);
    fw_ragdoll_id_t old = body->id;
    fw_ragdoll_snapshot_t before;
    if (!fw_ragdoll_scene_snapshot(&before, d->world, old, 1)) {
        return false;
    }
    for (unsigned j = 0; j < LC_REGION_COUNT; ++j) {
        lc_detach(scene, 0, (LcRegion)j, (LcVec){j % 2 ? 2.f : -2.f, 1, 0});
    }
    if (!doll_change(d, body, rig, 0, scene, NULL, NULL, s->scratch) ||
        fw_ragdoll_shapes(d->world, old, NULL, 0) || d->count != LC_REGION_COUNT || !verify_colliders(s)) {
        return false;
    }
    // Every transferred collider starts at the exact position of its source.
    const DollForm *full = d->forms[0][0];
    for (unsigned i = 0; i < d->count; ++i) {
        const Limb *limb = d->limb + i;
        const DollForm *form = d->forms[0][BODY_LAYOUTS + limb->region];
        fw_ragdoll_snapshot_t split;
        if (!fw_ragdoll_scene_snapshot(&split, d->world, limb->id, 1)) {
            return false;
        }
        for (unsigned j = 0; j < split.count; j++) {
            unsigned k = 0;
            while (k < full->count && strcmp(full->names[k], form->names[j])) {
                k++;
            }
            if (k == full->count) {
                return false;
            }
            fw_vec3_t delta = fw_sub(split.parts[j].position, before.parts[k].position);
            if (fw_dot(delta, delta) > .000001f) {
                return false;
            }
        }
    }
    // No late duplication on get-up and re-entry with the same injuries.
    scene->falling = 0;
    if (!doll_change(d, body, rig, 0, scene, NULL, NULL, s->scratch) || body->id.value) {
        return false;
    }
    lc_fall(scene, 0, (LcVec){0});
    if (!doll_change(d, body, rig, 0, scene, pose, NULL, s->scratch) || !verify_colliders(s)) {
        return false;
    }
    for (unsigned t = 2; t <= 3 * RATE; t++) {
        dolls_step(d, scene, t);
    }
    for (unsigned j = 0; j < d->count; ++j) {
        fw_vec3_t p;
        if (!d->limb[j].landed || !fw_ragdoll_center(d->world, d->limb[j].id, &p) || !isfinite(p.y) ||
            p.y < -.01f || p.y > .6f) {
            return false;
        }
    }
    fw_ragdoll_id_t head = d->limb[LC_HEAD].id;
    if (!fw_ragdoll_add_velocity(d->world, head, fw_vec3(0, 4, 0))) {
        return false;
    }
    for (unsigned t = 3 * RATE; t < 3 * RATE + 12; ++t) {
        dolls_step(d, scene, t);
    }
    fw_vec3_t loose, torso;
    if (!fw_ragdoll_center(d->world, head, &loose) || !fw_ragdoll_center(d->world, body->id, &torso) ||
        loose.y < .65f || torso.y > .5f) {
        return false;
    }
    for (unsigned t = 3 * RATE + 12; t <= 10 * RATE + 2; ++t) {
        dolls_step(d, scene, t);
    }
    if (d->count || fw_ragdoll_shapes(d->world, head, NULL, 0) ||
        fw_ragdoll_stats(d->world).bodies != body->form->count) {
        return false;
    }
    // Restore the full layout after respawn, then hit the whole roster in one tick.
    *scene = (LcScene){0};
    if (!doll_change(d, body, rig, 0, scene, NULL, NULL, s->scratch) || fw_ragdoll_stats(d->world).bodies) {
        return false;
    }
    Doll roster[LC_PLAYERS] = {0};
    for (unsigned i = 0; i < LC_PLAYERS; ++i) {
        lc_fall(scene, i, (LcVec){0});
        if (!doll_change(d, roster + i, rig, i, scene, pose, NULL, s->scratch) ||
            fw_ragdoll_shapes(d->world, roster[i].id, NULL, 0) != full->count) {
            return false;
        }
    }
    for (unsigned i = 0; i < LC_PLAYERS; ++i) {
        for (unsigned j = 0; j < LC_REGION_COUNT; ++j) {
            lc_detach(scene, i, (LcRegion)j, (LcVec){0});
        }
        if (!doll_change(d, roster + i, rig, i, scene, NULL, NULL, s->scratch)) {
            return false;
        }
    }
    fw_debris_stats_t stats = fw_ragdoll_stats(d->world);
    if (d->count != LC_FRAGMENTS || stats.bursts != LC_PLAYERS + LC_FRAGMENTS ||
        d->limb[0].player != LC_PLAYERS - (LC_FRAGMENTS + LC_REGION_COUNT - 1) / LC_REGION_COUNT ||
        d->limb[d->count - 1].player != LC_PLAYERS - 1) {
        return false;
    }
    puts("Physical separation, inherited pose, recovery, expiry and roster blast passed");
    return true;
}

// Compare the same release frame while paused and while playing. An
// in-place run has no world translation, but its hands still have velocity.
static bool check_studio_momentum(fw_game_t *g, int clip) {
    App *a = g->state;
    Studio *s = a->studio;
    fw_vec3_t stopped = {0};
    for (int moving = 0; moving < 2; ++moving) {
        studio_action(g, ST_CLIP, clip);
        s->time = s->duration * .25f - moving * FW_TICK_DT;
        s->playing = moving;
        studio_tick(g);
        s->cut = s->playing = true;
        s->region = LC_RIGHT_ARM;
        s->impulse = fw_vec3(0, 0, 0);
        for (int t = 0; t < 4; ++t) {
            studio_tick(g);
        }
        if (a->scene.fragments != 1 || a->fallFrame.limb[0].count != 3) {
            return false;
        }
        fw_vec3_t hand = a->fallFrame.limb[0].parts[2].position;
        if (!moving) {
            stopped = hand;
        } else {
            fw_vec3_t delta = fw_sub(hand, stopped);
            float separation = sqrtf(fw_dot(delta, delta));
            printf("Moving and paused hand separation %.3f m\n", separation);
            if (!isfinite(separation) || separation < .01f) {
                return false;
            }
        }
        studio_end_physics(s);
    }
    return true;
}

static bool check_studio_recovery(fw_game_t *g, int clip) {
    App *a = g->state;
    Studio *s = a->studio;
    const fw_rig_t *rig = a->avatar->rig;
    unsigned count = fw_rig_joint_count(rig);
    fw_joint_pose_t before[JOINTS];
    for (unsigned cut = 0; cut < 2; ++cut) {
        studio_action(g, ST_CLIP, clip);
        s->time = s->duration * .25f;
        s->playing = false;
        s->speed = 1;
        studio_tick(g);
        if (cut) {
            s->cut = s->playing = true;
            s->region = LC_RIGHT_ARM;
            s->impulse = fw_vec3(0, 0, 0);
        } else {
            studio_action(g, ST_RAGDOLL, 0);
        }
        for (unsigned t = 0; t < 2 * RATE; ++t) {
            studio_tick(g);
        }
        if (!s->falling || s->dolls.count != cut) {
            return false;
        }
        float time = s->time;
        unsigned marks = s->dolls.stains.sequence;
        for (unsigned j = 0; j < count; ++j) {
            int region = avatar_region(rig, j);
            if (region >= 0 && (s->actor.missing & (1u << region))) {
                continue;
            }
            if (!fw_pose_joint_world(s->pose, j, before + j)) {
                return false;
            }
        }
        s->playing = false;
        studio_action(g, ST_STAND, 0);
        studio_tick(g);
        if (!s->rise.active || s->falling || s->actor.id.value || s->rise.elapsed || s->clip != clip ||
            s->time != time || s->dolls.count != cut ||
            s->actor.missing != (cut ? 1u << LC_RIGHT_ARM : 0)) {
            return false;
        }
        for (unsigned j = 0; j < count; ++j) {
            int region = avatar_region(rig, j);
            if (region >= 0 && (s->actor.missing & (1u << region))) {
                continue;
            }
            fw_joint_pose_t now;
            if (!fw_pose_joint_world(s->pose, j, &now)) {
                return false;
            }
            fw_vec3_t delta = fw_sub(now.position, before[j].position);
            if (fw_dot(delta, delta) > 1e-8f) {
                return false;
            }
        }
        studio_action(g, ST_PLAY, 0);
        for (unsigned t = 0; t < 10; ++t) {
            studio_tick(g);
        }
        if (s->rise.elapsed || s->playing) {
            return false;
        }
        studio_action(g, ST_PLAY, 0);
        s->speed = .5f;
        for (unsigned t = 0; t < RATE; ++t) {
            studio_tick(g);
        }
        if (fabsf(s->rise.elapsed - .5f) > .00001f || !s->rise.active || !s->pose) {
            return false;
        }
        s->speed = 2;
        for (unsigned t = 0; t < RATE; ++t) {
            studio_tick(g);
            if (!s->pose || !fw_pose_finish(s->pose, s->scratch)) {
                return false;
            }
        }
        if (s->rise.active || s->falling || !s->playing || s->time == time || s->dolls.count != cut ||
            s->dolls.stains.sequence < marks || s->actor.missing != (cut ? 1u << LC_RIGHT_ARM : 0)) {
            return false;
        }
        int hips = fw_rig_joint(rig, "Hips");
        if (hips < 0 || fabsf(s->origin.position.x - before[hips].position.x) > .0001f ||
            fabsf(s->origin.position.z - before[hips].position.z) > .0001f) {
            return false;
        }
        // A fresh hit interrupts the recovery and hands the current pose back
        // to physics. Seeking restores the intact, original preview origin.
        s->kick = s->playing = true;
        s->impulse = fw_vec3(0, 10, 0);
        s->contact = s->origin.position;
        s->hitPart = 0;
        studio_tick(g);
        studio_action(g, ST_STAND, 0);
        studio_tick(g);
        for (unsigned t = 0; t < 6; ++t) {
            studio_tick(g);
        }
        if (!s->rise.active) {
            return false;
        }
        s->kick = true;
        studio_tick(g);
        if (!s->falling || !s->actor.id.value || s->rise.active || s->dolls.count != cut) {
            return false;
        }
        studio_action(g, ST_HOME, 0);
        studio_tick(g);
        if (s->dolls.world || s->rise.motion[0].binding.clip || s->actor.missing || s->origin.position.x ||
            s->origin.position.z || s->origin.scale != 1) {
            return false;
        }
    }
    s->speed = 1;
    puts("Studio stand up: exact handoff, pause, speed, resume, cuts, interruption and reset passed");
    return true;
}

// Check mesh coverage and transformed placement, including the head sphere offset.
static void studio_check(fw_game_t *g) {
    App *a = g->state;
    if (a->clock == 1) {
        studio_open(g);
        if (!a->studio || !a->avatars) {
            fail(g, "cannot open studio");
            return;
        }
        Studio *s = a->studio;
        if (!body_physics_check(a->avatar->rig, s->scratch)) {
            return fail(g, "shared body physics");
        }
        for (int i = 0; i < s->localCount; ++i) {
            for (int j = 0; j < i; ++j) {
                if (!strcmp(s->clips[i].target, s->clips[j].target)) {
                    return fail(g, "duplicate animation export target");
                }
            }
        }
        for (int i = 0; i < s->clipCount; i++) {
            studio_action(g, ST_CLIP, i);
            if (!s->duration) {
                fail(g, "unavailable animation");
                return;
            }
            s->time = s->duration * .5f;
            s->playing = false;
            studio_tick(g);
            if (!s->pose || !fw_pose_finish(s->pose, s->scratch)) {
                fail(g, "motion sampling");
                return;
            }
        }
        printf("Sampled %d clips at midpoint\n", s->clipCount);
        for (int i = 0; i < s->clipCount; ++i) {
            if (!strcmp(s->clips[i].name, "run")) {
                if (!check_studio_momentum(g, i)) {
                    return fail(g, "animation velocity at laser hit");
                }
                if (!check_studio_recovery(g, i)) {
                    return fail(g, "studio stand up");
                }
            }
        }
        if (!check_separation(a)) {
            return fail(g, "physical separation");
        }
        studio_end_physics(s);
        studio_action(g, ST_CLIP, 0);
        studio_action(g, ST_RAGDOLL, 0);
        return;
    }
    Studio *s = a->studio;
    fw_vec3_t p;
    if (!s || !s->falling || !s->pose || !fw_ragdoll_center(s->dolls.world, s->actor.id, &p) ||
        !isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z) || p.y < -.1f || p.y > 6) {
        fail(g, "unstable ragdoll");
        return;
    }
    if (a->clock == 360) {
        printf("Rest height %.3f\n", p.y);
        if (p.y > .6f) {
            fail(g, "ragdoll did not fall");
            return;
        }
        studio_action(g, ST_KICK, 0);
        s->aiming = false;
        s->kick = true;
        s->contact = p;
        s->impulse = fw_vec3(0, 86, 0);
    }
    if (a->clock == 372) {
        printf("Post-impulse height %.3f\n", p.y);
        if (p.y < .25f) {
            fail(g, "ragdoll did not wake");
            return;
        }
    }
    if (a->clock == 600) {
        studio_action(g, ST_RAGDOLL, 0);
        if (s->dolls.world || s->falling) {
            fail(g, "physics leaked");
            return;
        }
        leave(g);
        fw_game_exit(g, 0);
    }
}

// Physical bindings feed Fieldwork's action map. Use the same queued edge path headlessly.
static void controls_test(fw_game_t *g) {
    App *a = g->state;
    LcRound *r = &a->round;
    const int w = 3, shift = KEY_BOOST_EXTRA;
    bool ok = a->screen == HOW;
    switch (a->clock) {
    case 1:
        preparation_focus(a, true);
        ok &= fw_game_press(g, w);
        break;
    case 2:
        ok &= r->held == BOOST && r->pressed == BOOST && fw_game_press(g, shift);
        break;
    case 3:
        ok &= r->held == BOOST && !r->pressed && fw_game_release(g, w);
        break;
    case 4:
        ok &= r->held == BOOST && !r->released && fw_game_release(g, shift);
        break;
    case 5:
        ok &= !r->held && r->released == BOOST && fw_game_press(g, shift) && fw_game_press(g, w);
        break;
    case 6:
        ok &= r->pressed == BOOST && fw_game_release(g, shift);
        break;
    case 7:
        ok &= r->held == BOOST && !r->released && fw_game_release(g, w) && fw_game_tap(g, KEY_PRIMARY);
        break;
    case 8:
        ok &= !r->held && r->released == (BOOST | THROW) && r->pressed == THROW;
        a->screen = OPTIONS;
        a->rebind = 0;
        studio_key(g, FW_KEY_A);
        ok &= a->profile.keys[0] == FW_KEY_A && a->profile.keys[1] == FW_KEY_SPACE;
        save(a);
        load(a);
        ok &= apply_keys(a, a->profile.keys) && fw_bindings_get(g->input, 0, false)->key == FW_KEY_A;
        char hint[64];
        ok &= control_prompt(a, "{left}", hint, sizeof hint) && !strcmp(action_hint(a, LEFT), hint);
        ok &= control_prompt(a, "{action}", hint, sizeof hint) && !strcmp(action_hint(a, ACTION), hint);
        ok &= control_prompt(a, "{throw}", hint, sizeof hint) &&
              !strcmp(action_hint(a, THROW | RECALL), hint);
        if (ok) {
            fw_game_exit(g, 0);
        }
        break;
    default:
        ok = false;
    }
    if (!ok) {
        fail(g, "combined action edges / rebinding");
    }
}
static void pause_test(fw_game_t *g) {
    App *a = g->state;
    int duration = atoi(getenv("LC_PAUSE"));
    if (a->screen == HOW) {
        countdown(g);
        if (a->intro) {
            preparation_vote(g);
        }
        a->prep.flow.age = a->prep.flow.go_at - 2.f / RATE;
        input(g, &(fw_game_event_t){.type = FW_GAME_FOCUS_LOST});
        if (!fw_game_paused(g)) {
            fail(g, "focus pause");
        }
        studio_key(g, FW_KEY_ESCAPE);
        if (a->screen != COUNTDOWN || fw_game_paused(g)) {
            fail(g, "countdown resume");
        }
    } else if (a->screen == LIVE) {
        // Overlapping nominations stay seekable through a pause and must
        // match the corresponding prefix of the final, immediate capture.
        if (a->roundTicks == 21 || a->roundTicks == 23) {
            lc_highlight(&a->round, 0, "prefix", 500 + (int)a->roundTicks);
        }
        if (a->roundTicks == 25 && duration && !a->script && !fw_game_tap(g, KEY_BACK)) {
            fail(g, "pause injection");
        }
        if (a->roundTicks == 65) {
            lc_highlight(&a->round, 0, "probe", 1000);
            lc_win(&a->round, 0);
        }
    } else if (a->screen == PAUSED) {
        if (!fw_game_paused(g) || a->roundTicks != 26) {
            fail(g, "pause advanced simulation");
        }
        if (++a->script == duration) {
            studio_key(g, FW_KEY_ESCAPE);
        }
    } else if (a->screen == PLAYBACK) {
        if (a->best.frame_count != 65 || a->script != duration) {
            return fail(g, "replay length");
        }
        static LcScene frame, prefix;
        for (int k = 0; k < 2; k++) {
            const Highlight *h = a->earlier + k;
            if (!h->frames || h->frame_count != 23 - 2 * k || h->copied != h->frame_count ||
                memcmp(h->frames, a->best.frames, sizeof *h->frames * h->frame_count)) {
                return fail(g, "incremental highlight changed across pause or replacement");
            }
            for (int j = h->frame_count - 1; j >= 0; --j) {
                replay_scene(&prefix, h->frames, h->sand, j);
                replay_scene(&frame, a->best.frames, a->best.sand, j);
                if (memcmp(&frame, &prefix, sizeof frame)) {
                    return fail(g, "earlier replay surface changed");
                }
            }
        }
        for (int j = 0; j < 65; j++) {
            replay_scene(&frame, a->best.frames, a->best.sand, j);
            if (!frame.boxes && !frame.props) {
                return fail(g, "empty scene in replay");
            }
        }
        if (memcmp(&frame, &a->scene, sizeof a->scene)) {
            return fail(g, "final frame");
        }
        const char *output = getenv("LC_RECORD");
        FILE *f = output ? fopen(output, "wb") : NULL;
        size_t bytes = replay_sand_bytes(a->best.sand);
        if (!f) {
            return fail(g, "probe file");
        }
        bool wrote = fwrite(a->best.frames, sizeof *a->best.frames, 65, f) == 65 &&
                     (!bytes || fwrite(a->best.sand, 1, bytes, f) == bytes);
        if (fclose(f) || !wrote) {
            return fail(g, "probe output");
        }
        a->screen = LIVE;
        pause_game(g, true);
        leave(g);
        if (fw_game_paused(g) || a->screen != HOME) {
            return fail(g, "paused exit");
        }
        fw_game_exit(g, 0);
    } else if (a->clock > duration + 100) {
        fail(g, "pause timeout");
    }
}
static void preparation_test(fw_game_t *g) {
    App *a = g->state;
    bool ok = true;
    switch (a->script) {
    case 0: {
        int index = -1;
        for (int k = 0; k < a->total; ++k) {
            if (!strcmp(a->items[k].id, "preparation_fixture")) {
                index = k;
            }
        }
        if (index < 0) {
            return fail(g, "missing preparation fixture");
        }
        a->bots = 3;
        start(g, index);
        ok = a->screen == HOW && a->prep.customPracticeActive && a->prep.guide.count >= 3;
        countdown(g);
        ok &= a->screen == HOW && !a->prep.presentation && !prep_consumed(&a->prep.session, current(a)->id);
        break;
    }
    case 1:
        ok = a->round.tick == 0 && a->roundTicks == 0 && !a->best.frames && a->prep.practiceTick > 0;
        preparation_action(g, 7, 4);
        ok &= a->prep.context.settings.round.value[0] == 4 && a->prep.context.settings.round.revision == 2;
        preparation_focus(a, true);
        input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_RETURN});
        ok &= a->screen == HOW && (a->round.pressed & ACTION);
        break;
    case 2: {
        countdown(g);
        ok = a->intro && !a->round.tick && !a->round.time && !a->round.practice && !a->prep.practiceState &&
             *(float *)a->state == 4;
        // Use the host's authoritative roster ingress to exercise four humans.
        for (unsigned k = 0; k < 4; ++k) {
            a->prep.context.players[k].human = true;
        }
        prep_roster(&a->prep.flow, a->prep.context.players, 4);
        preparation_vote(g);
        ok &= a->intro;
        prep_vote(&a->prep.flow, a->prep.flow.session, a->prep.flow.round, 2);
        ok &= !prep_majority(&a->prep.flow);
        prep_vote(&a->prep.flow, a->prep.flow.session, a->prep.flow.round, 3);
        preparation_vote(g);
        ok &= a->prep.flow.phase == LC_PREP_BRIEFING && !a->intro &&
              prep_consumed(&a->prep.session, current(a)->id);
        unsigned *story = a->prep.presentation;
        ok &= story[0] == 2 && story[1] == 1;
        break;
    }
    case 3:
        ok = a->prep.flow.phase == LC_PREP_BRIEFING && !a->round.tick;
        preparation_vote(g);
        ok &= a->prep.flow.phase == LC_PREP_BRIEFING;
        a->prep.flow.age = a->prep.flow.go_at - .5f / RATE;
        break;
    case 4:
        ok = a->screen == LIVE && !a->round.tick && !a->round.time && !a->prep.presentation;
        start(g, a->current);
        preparation_practice(g);
        countdown(g);
        ok &= !a->intro && a->prep.flow.phase == LC_PREP_BRIEFING;
        break;
    case 5:
        series(g);
        preparation_practice(g);
        countdown(g);
        ok = a->intro && !prep_consumed(&a->prep.session, current(a)->id);
        start(g, a->current); // Aborting before completion must allow another viewing.
        preparation_practice(g);
        countdown(g);
        ok &= a->intro;
        a->prep.flow.age = a->prep.flow.cinematic_end - .5f / RATE;
        break;
    case 6:
        ok = !a->intro && prep_consumed(&a->prep.session, current(a)->id);
        leave(g);
        ok &= !a->prep.session.count && !a->prep.presentation && !a->prep.practiceState;
        if (ok) {
            puts("Preparation lifecycle, practice isolation, setup, majority, replay and reset passed");
            fw_game_exit(g, 0);
            return;
        }
        break;
    default:
        ok = false;
    }
    if (!ok) {
        return fail(g, "preparation lifecycle");
    }
    ++a->script;
}

void script_step(fw_game_t *g) {
    App *a = g->state;
    const char *mode = g->launch;
    if (getenv("LC_SYNC_CASES")) {
        void preparation_audio_cases(fw_game_t *);
        preparation_audio_cases(g);
        return;
    }
    if (getenv("LC_OWNERSHIP_CASES")) {
        void ownership_cases(fw_game_t *);
        ownership_cases(g);
        return;
    }
    if (!strcmp(mode, "--recovery-test")) {
        bool recovery_test(fw_game_t *);
        if (a->clock == 1) {
            if (!recovery_test(g)) {
                return fail(g, "shared character recovery");
            }
            fw_game_exit(g, 0);
        }
        return;
    }
    if (getenv("LC_SURFACE_CASES")) {
        void surface_cases(fw_game_t *);
        surface_cases(g);
        return;
    }
    if (getenv("LC_INPUT_CASES")) {
        void input_cases(fw_game_t *);
        input_cases(g);
        return;
    }
    if (getenv("LC_PREGAME_CASES")) {
        void pregame_cases(fw_game_t *);
        pregame_cases(g);
        return;
    }
    if (getenv("LC_PREGAME_TEST")) {
        preparation_test(g);
        return;
    }
    if (!strcmp(mode, "--studio-test")) {
        studio_check(g);
        return;
    }
    if (a->scripted) {
        if (getenv("LC_REWIND_TEST")) {
            return;
        }
        // Wait for the same readiness gate as Start. Scenarios that inspect
        // optional cues must additionally wait for the last effect to decode.
        if (a->screen == HOW && current(a) && !in_playground(a)) {
            static unsigned waiting;
            bool effects = getenv("LC_FLOW") || getenv("LC_WIND") || getenv("LC_REVIEW_AUDIO");
            if (a->prep.context.resources == LC_LOAD_PENDING || a->prep.loading.state == LC_LOAD_PENDING ||
                (effects && a->localAudio && a->audioLoadIndex < current(a)->effectCount &&
                 !a->audioLoadFailed)) {
                if (++waiting > 900) {
                    return fail(g, "preparation readiness timeout");
                }
                --a->clock;
                return;
            }
            waiting = 0;
        }
        inspect(g);
        return;
    }
    if (a->clock == 1) {
        printf("Catalog: %d games\n", a->total);
        if (!strcmp(mode, "--conformance")) {
            for (int k = 0; k <= a->total; k++) {
                int index = k == a->total ? STUDIO_SLOT : k;
                Item *item = &a->items[index];
                if (!*item->id) {
                    continue;
                }
                a->bots = a->lab.bots = item->min - 1;
                start(g, index);
                if (a->screen != HOW || current(a) != item || item->studio != (index == STUDIO_SLOT)) {
                    return fail(g, "practice activation");
                }
                LcRound *r = &a->round;
                for (unsigned tick = 0; tick < 4 && r->winner == -1; tick++) {
                    r->pressed = tick == 1 ? SPRINT : 0;
                    r->held = BOOST;
                    sample_round(a);
                    if (r->tick != tick + 1 || r->pressed || r->released || r->hit.valid || r->laser.hit) {
                        return fail(g, "fixed tick contract");
                    }
                    if (a->scene.boxes > LC_BOXES || a->scene.props > ARRAY(a->scene.prop) ||
                        !isfinite(a->scene.eye.x + a->scene.eye.y + a->scene.eye.z + a->scene.fov)) {
                        return fail(g, "invalid presentation");
                    }
                }
                printf("Loaded %s %s\n", item->studio ? "studio" : "game", item->id);
                leave(g);
            }
            fw_game_exit(g, 0);
            return;
        }
        if (!strcmp(mode, "--catalog")) {
            for (int i = 0; i < a->total; i++) {
                printf("%s %s\n", a->items[i].id, *a->items[i].error ? a->items[i].error : "available");
            }
            fw_game_exit(g, 0);
            return;
        }
        if (!strcmp(mode, "--scale")) {
            for (int k = 0; k < a->total; k++) {
                if (a->items[k].game || a->items[k].so || a->items[k].props[0].data || *a->items[k].error) {
                    fail(g, "eager catalog");
                    return;
                }
            }
            a->mode = 1;
            a->party = true;
            a->bots = 1;
            for (int k = 0; k < a->total; k++) {
                after(a);
                if (a->choices < 2 || a->ballot[0] < 0 || a->items[a->ballot[0]].played) {
                    fail(g, "selection repeat");
                    return;
                }
                a->items[a->ballot[0]].played = true;
            }
            after(a);
            if (a->choices < 2) {
                fail(g, "empty refill");
                return;
            }
            printf("Selected %d unique entries and refilled\n", a->total);
            fw_game_exit(g, 0);
            return;
        }
        if (!strcmp(mode, "--wardrobe")) {
            for (int fit = 0; fit < 2; fit++) {
                for (int look = 0; look < 6; look++) {
                    a->profile.value[BODY] = fit;
                    a->profile.value[OUTFIT] = look;
                    a->profile.value[HAIR] = look * 5 + 1;
                    a->profile.value[HAT] = look % 3;
                    preview(g);
                    if (!a->avatars) {
                        fail(g, "wardrobe");
                        return;
                    }
                    printf("Loaded %s, fit %d\n", styles[look], fit);
                }
            }
            fw_game_exit(g, 0);
            return;
        }
        if (!strcmp(mode, "--profile")) {
            if (getenv("LC_WRITE_PROFILE")) {
                SET(a->profile.name, "Artemis");
                a->profile.value[OUTFIT] = 1;
                a->profile.value[METAL1] = 4;
                save(a);
            }
            if (strcmp(a->profile.name, "Artemis") || a->profile.value[OUTFIT] != 1 ||
                a->profile.value[METAL1] != 4) {
                fail(g, "profile");
                return;
            }
            fw_game_exit(g, 0);
            return;
        }
        if (!strcmp(mode, "--refresh")) {
            if (!getenv("LC_TEST_PACKAGE")) {
                fail(g, "missing fixture");
                return;
            }
            const char *folder = getenv("LC_TEST_PACKAGE");
            int count = a->total;
            char dest[120];
            const char *name = getenv("LC_TEST_ID");
            if (!name) {
                fail(g, "missing id");
                return;
            }
            SET(dest, "installed/%.43s", name);
            if (!SDL_RenamePath(folder, dest)) {
                fail(g, "install fixture");
                return;
            }
            scan(g);
            bool studio = getenv("LC_TEST_STUDIO") != NULL;
            int index = studio ? STUDIO_SLOT : count;
            if (a->total != count + !studio || strcmp(a->items[index].id, name) || !activate(a, index) ||
                !prepare(g, 1)) {
                fail(g, "refresh");
                return;
            }
            leave(g);
            if (!SDL_RenamePath(dest, folder)) {
                fail(g, "remove fixture");
                return;
            }
            scan(g);
            if (a->total != count || (studio && *a->items[STUDIO_SLOT].id)) {
                fail(g, "stale catalog");
                return;
            }
            printf("Installed and removed %s in one process\n", name);
            fw_game_exit(g, 0);
            return;
        }
        if (!a->total) {
            fail(g, "empty catalog");
            return;
        }
        a->bots = getenv("LC_BOTS") ? lc_clamp(atoi(getenv("LC_BOTS")), 1, LC_PLAYERS - 1) : 1;
        a->party = !strcmp(mode, "--party");
        a->target = 2;
        const char *only = getenv("LC_ONLY");
        int found = 0;
        if (only) {
            for (int i = 0; i < a->total; i++) {
                a->items[i].pool = !strcmp(a->items[i].id, only);
                if (a->items[i].pool) {
                    found = i;
                }
            }
            if (!a->items[found].pool) {
                fail(g, "missing requested game");
                return;
            }
        }
        a->mode = getenv("LC_MODE") ? atoi(getenv("LC_MODE")) : 0;
        a->rematch = !!getenv("LC_REMATCH");
        if (!a->party) {
            a->bots = lc_clamp(a->bots, a->items[found].min - 1, a->items[found].max - 1);
        }
        a->current = found;
        const char *probe = getenv("LC_CHECK_CLIP");
        if (probe) {
            if (!activate(a, found)) {
                return fail(g, "clip fixture");
            }
            for (int fit = 0; fit < limits[BODY]; ++fit) {
                a->profile.value[BODY] = fit;
                if (!prepare(g, 2)) {
                    return fail(g, "clip preparation");
                }
                for (unsigned j = 0; j < a->avatars; ++j) {
                    const Binding *b = avatar_binding(&a->avatar[j], probe);
                    printf("Fit %d seat %u %s -> %s\n", fit, j, probe, b ? b->clip->name : "unbound");
                }
            }
            fw_game_exit(g, 0);
            return;
        }
        series(g);
        if (getenv("LC_BADGE")) {
            if (a->screen != HOW) {
                fail(g, "badge fixture");
                return;
            }
            if (a->profile.unlocked && strcmp(a->profile.award[0].id, current(a)->id)) {
                fail(g, "achievement not restored");
                return;
            }
            if (getenv("LC_RELOAD") && a->profile.unlocked != 1) {
                fail(g, "expected existing award");
                return;
            }
        }
    }
    if (!strcmp(mode, "--controls-test")) {
        return controls_test(g);
    }
    if (getenv("LC_PAUSE")) {
        return pause_test(g);
    }
    if (a->screen == HOW) {
        preparation_focus(a, true);
        if (a->round.tick >= 5 || (current(a)->game->practice.mode != LC_GAME_PRACTICE && a->clock >= 6)) {
            if (a->roundTicks || a->best.frames) {
                fail(g, "practice leak");
                return;
            }
            countdown(g);
            if (a->intro) {
                preparation_vote(g);
            }
            a->prep.flow.age = a->prep.flow.go_at - 2.f / RATE;
        }
    } else if (a->screen == LIVE) {
        if (getenv("LC_BADGE")) {
            lc_badge(&a->round, 0);
            lc_win(&a->round, 0);
        } else if (a->clock % 12 == 0) {
            a->round.pressed = ACTION;
        }
    } else if (a->screen == RESULT) {
        printf("Finished %s, winner %d, ticks %d, replay %d frames\n", current(a)->id, a->round.winner,
               a->roundTicks, a->frame);
        if (a->track && a->round.rank && !a->frame) {
            fail(g, "no replay");
            return;
        }
        if (a->party) {
            after(a);
        } else if (getenv("LC_BADGE")) {
            if (a->wins[0] != a->script + 1 || a->profile.unlocked != 1 ||
                strcmp(a->profile.award[0].id, current(a)->id)) {
                fail(g, "award counting");
                return;
            }
            if (!a->script++) {
                start(g, a->current);
            } else {
                printf("Repeat badge, one persistent unlock\n");
                fw_game_exit(g, 0);
            }
            return;
        } else if (!getenv("LC_ONLY") && ++a->script < a->total) {
            int requested = getenv("LC_BOTS") ? atoi(getenv("LC_BOTS")) : 1;
            a->bots = lc_clamp(requested, a->items[a->script].min - 1, a->items[a->script].max - 1);
            start(g, a->script);
        } else {
            fw_game_exit(g, 0);
            return;
        }
    } else if (a->screen == BALLOT) {
        choose(g, 0);
    } else if (a->screen == CHAMPION) {
        if (a->wins[a->champion] != a->target) {
            fail(g, "double counted");
            return;
        }
        if (!a->script && a->reel[0].frames) {
            a->script = 1;
            a->play = 0;
            a->frame = 0;
            a->current = a->reel[0].index;
            if (!prepare(g, a->bots + 1)) {
                fail(g, "reel rig");
                return;
            }
            a->screen = PLAYBACK;
        } else {
            for (int i = 1; i < 3; i++) {
                if (a->reel[i].rank > a->reel[i - 1].rank) {
                    fail(g, "reel order");
                    return;
                }
            }
            printf("Champion %d, ranked highlights %d / %d / %d\n", a->champion, a->reel[0].rank,
                   a->reel[1].rank, a->reel[2].rank);
            fw_game_exit(g, 0);
            return;
        }
    } else if (a->screen != COUNTDOWN && a->screen != PLAYBACK) {
        fail(g, "session aborted");
        return;
    }
    if (a->clock > 120000) {
        fail(g, "round timeout");
    }
}
// Exercise the actual engine boundary between frames, including worker
// publication, the keyboard path and rebuilding an active solver after a cut.
typedef struct {
    LcRound round;
    LcScene scene;
    FallFrame frame;
    unsigned pending;
    uint64_t effect, mark;
    unsigned char state[];
} Probe;

static Probe *remember(App *a) {
    size_t bytes = current(a)->game->state_size;
    Probe *p = malloc(sizeof *p + bytes);
    if (p) {
        p->round = a->round;
        p->scene = a->scene;
        p->frame = a->fallFrame;
        p->pending = a->pendingCount;
        p->effect = *a->effectTick;
        p->mark = *a->markTick;
        memcpy(p->state, a->state, bytes);
    }
    return p;
}

static bool matches(App *a, const Probe *p) {
    return !memcmp(p->state, a->state, current(a)->game->state_size) &&
           !memcmp(&p->round, &a->round, sizeof p->round) &&
           !memcmp(&p->scene, &a->scene, sizeof p->scene) &&
           !memcmp(&p->frame, &a->fallFrame, sizeof p->frame) && p->pending == a->pendingCount &&
           p->effect == *a->effectTick && p->mark == *a->markTick;
}

static void rewind_recovery(fw_game_t *g) {
    static Probe *before, *after;
    App *a = g->state;
    if (a->clock > 310) {
        return fail(g, "recovery rewind timeout");
    }
    if (a->screen == HOME) {
        playground_start(g, 0);
        return;
    }
    bool recovery_shape(App *, fw_alloc_t *);
    fw_alloc_t *scratch = fw_alloc_create("recovery shape", 8u << 20, 0);
    bool shape = scratch && recovery_shape(a, scratch);
    fw_alloc_release(scratch);
    if (!shape) {
        return fail(g, "recovery body shape");
    }
    unsigned t = a->round.tick;
    if (t == 2) {
        a->round.pressed = RECALL;
    }
    if (t == 45) {
        a->round.pressed = ACTION;
    }
    if (t == 50 && !a->script) {
        if (!(a->scene.recovering & 1) || !a->fallFrame.recovery[0].source.count ||
            a->fallFrame.pose[0].count || !(before = remember(a))) {
            return fail(g, "capture live recovery");
        }
    }
    if (t == 60 && !a->script) {
        if (!(after = remember(a)) || fw_game_rewind_ticks(g, 10) != 10 || !matches(a, before)) {
            return fail(g, "restore mid recovery");
        }
        a->script = 1;
        return;
    }
    if (t == 60 && a->script == 1) {
        if (!matches(a, after)) {
            return fail(g, "recovery resimulation changed");
        }
        free(before);
        free(after);
        before = after = NULL;
        a->round.pressed = RECALL;
        a->script = 2;
    }
    if (t == 61) {
        if (!a->fallFrame.pose[0].count || a->scene.recovering || a->fallFrame.recovery[0].source.count) {
            return fail(g, "interrupt recovery with another fall");
        }
    }
    if (t == 106) {
        if (a->fallFrame.pose[0].parts[0].position.y > 2) {
            return fail(g, "interrupted recovery launched the body");
        }
        a->round.pressed = ACTION;
    }
    if (t == 125) {
        before = remember(a);
        if (!(a->scene.recovering & 1) || !before || !fw_game_reallocate_world(g, FW_WORLD_DEFAULT_BYTES) ||
            !matches(a, before)) {
            return fail(g, "recovery world relocation");
        }
        free(before);
        before = NULL;
    }
    if (t == 260) {
        if (a->scene.recovering || a->scene.falling || a->fallFrame.recovery[0].source.count) {
            return fail(g, "controller handback after recovery");
        }
        a->round.held = BOOST;
    }
    if (t == 267) {
        if (strcmp(a->scene.actor[0].clip, "run")) {
            return fail(g, "movement after recovery");
        }
        leave(g);
        if (fw_game_rewind_info(g).image_bytes || fw_game_rewind_ticks(g, 1)) {
            return fail(g, "recovery retained after unloading");
        }
        puts("Live rewind passed for playground-recovery");
        fw_game_exit(g, 0);
    }
}

static void rewind_test(fw_game_t *g, const char *id) {
    if (!strcmp(id, "playground-recovery")) {
        return rewind_recovery(g);
    }
    static Probe *before, *after;
    App *a = g->state;
    bool lab = !strcmp(id, "playground");
    if (a->clock > 45) {
        return fail(g, "rewind timeout");
    }
    if (a->screen == HOME) {
        if (*fw_game_rewind_hint(g) || fw_game_rewind_info(g).image_bytes) {
            return fail(g, "menu recorded");
        }
        if (lab) {
            playground_start(g, 1);
        } else {
            int k = 0;
            while (k < a->total && strcmp(id, a->items[k].id)) {
                ++k;
            }
            if (k == a->total) {
                return fail(g, "rewind package missing");
            }
            start(g, k);
        }
        if (a->screen != HOW || !a->effectTick || !a->markTick) {
            return fail(g, "rewind setup");
        }
        return;
    }
    if (!lab && a->screen == HOW) {
        preparation_focus(a, true);
        if (a->round.tick == 3) {
            countdown(g);
            if (a->intro) {
                preparation_vote(g);
            }
            a->prep.flow.age =
                a->prep.flow.go_at - .5f / RATE; // Let the normal countdown clear any intro-only state.
            if (fw_game_rewind_ticks(g, 1) || fw_game_rewind_info(g).image_bytes) {
                return fail(g, "practice crossed into countdown");
            }
        }
        return;
    }
    unsigned t = a->round.tick;
    if (!t) {
        return;
    }
    if (a->script == 2) {
        if (t == 15 && fw_game_rewind_info(g).active && *fw_game_checkpoint_notice(g)) {
            return; // Keep the key held across another published frame.
        }
        if (t != 14 || !fw_game_rewind_info(g).active || (lab && !a->fallFrame.limb[0].count) ||
            !fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_UP, .key = FW_KEY_BACKSPACE})) {
            return fail(g, "Backspace did not rewind");
        }
        ++a->script;
        return;
    }
    if (a->script == 3) {
        if (t == 15 && !fw_game_rewind_info(g).active) {
            return;
        }
        if (t != 16 || !matches(a, after) || fw_game_rewind_info(g).active ||
            fw_game_rewind_ticks(g, 100) != 15 || a->round.tick != 1 || a->scene.fragments ||
            a->best.frames || a->fallFrame.pose[0].count) {
            return fail(g, "release or branch boundary");
        }
        free(before);
        free(after);
        a->round.pressed = lab ? RECALL : ACTION;
        ++a->script;
        return;
    }
    if (a->script == 4) {
        if (t != 2 || (lab && !a->fallFrame.pose[0].count) ||
            !fw_game_reallocate_world(g, FW_WORLD_DEFAULT_BYTES) ||
            !fw_world_contains(g->level, a->state)) {
            return fail(g, "new branch or world relocation");
        }
        ++a->script;
        return;
    }
    if (a->script == 5) {
        if (t != 3 || (lab && !a->fallFrame.pose[0].count)) {
            return fail(g, "continued play after relocation");
        }
        leave(g);
        if (fw_game_rewind_info(g).image_bytes || fw_game_rewind_ticks(g, 1)) {
            return fail(g, "history still reachable after unloading");
        }
        printf("Live rewind passed for %s\n", id);
        fw_game_exit(g, 0);
        return;
    }
    if (t == 4 && !lab) {
        lc_highlight(&a->round, 0, "old", 10000);
    }
    if (t == 5 && lab) {
        a->round.pressed = RECALL;
    }
    if (t == 6 && current(a)->effectCount && a->effects[0]) {
        lc_cue(&a->scene.audio, current(a)->effects[0].name, LC_EFFECT, 6.f / RATE);
        submit_cues(a);
    }
    if (t == 7) {
        a->round.held = BOOST;
    }
    if (t == 8) {
        a->round.held = 0; // Released after the recorded tick. Must stay released on restore.
        if ((lab && !a->fallFrame.pose[0].count) || !(before = remember(a))) {
            return fail(g, "could not sample first pose");
        }
    }
    if (t == 10) {
        if (lab) {
            a->round.laser.hit = true;
            a->round.laser.region = LC_RIGHT_LEG;
            a->round.laser.player = 0;
            a->round.laser.at = a->scene.actor[0].at;
        } else {
            lc_highlight(&a->round, 1, "future", 20000);
        }
    }
    if (t != 16) {
        return;
    }
    if (!a->script) {
        if ((lab && (!a->scene.fragments || !a->fallFrame.limb[0].count)) ||
            (!lab && a->track && a->best.rank != 20000) || !(after = remember(a))) {
            return fail(g, "second pose or future highlight");
        }
        if (fw_game_rewind_ticks(g, 8) != 8 || !matches(a, before) ||
            (!lab && a->track && a->best.rank != 10000)) {
            return fail(g, "restored state or highlight");
        }
    } else {
        if (!matches(a, after)) {
            return fail(g, "resimulation changed");
        }
        if (!fw_game_inject_input(g, (fw_game_input_t){.kind = FW_INPUT_DOWN, .key = FW_KEY_BACKSPACE})) {
            return fail(g, "Backspace input");
        }
    }
    ++a->script;
}

// Exercise a real wrap of the recording ring, rewind through a blast and
// nominate the re-simulated scene. Compare both sides of the cut to live data.
static void sand_rewind_test(fw_game_t *g) {
    App *a = g->state;
    static LcScene *before, *after;
    static unsigned impact, particles;
    if (a->screen == LIVE) {
        const LcScene *s = &a->scene;
        if (!before) {
            before = malloc(sizeof *before);
            if (!before) {
                return fail(g, "sand probe allocation");
            }
        }
        if (!impact) {
            if (!s->sandHistory.blast[0].radius) {
                *before = *s;
                return;
            }
            impact = s->sandHistory.blast[0].tick;
        }
        if (a->round.tick != impact + 7) {
            return;
        }
        if (!after) {
            after = malloc(sizeof *after);
            if (!after) {
                return fail(g, "sand probe allocation");
            }
            *after = *s;
            particles = fw_particles_count(g->level);
            if (impact <= TRACK_TICKS || !before->sandHistory.count || !before->warning.radius ||
                fw_game_rewind_ticks(g, 8) != 8 || memcmp(s, before, sizeof *s)) {
                return fail(g, "restoring sand before the blast");
            }
        } else {
            if (memcmp(s, after, sizeof *s) || particles != fw_particles_count(g->level)) {
                return fail(g, "sand or spray changed on resimulation");
            }
            lc_highlight(&a->round, 0, "Sand probe", 1000000);
            lc_win(&a->round, 0);
        }
    } else if (a->screen == PLAYBACK) {
        const Highlight *h = &a->best;
        if (!after || h->copied != HIGHLIGHT_TICKS || !h->sand) {
            return fail(g, "sand clip");
        }
        LcScene sample;
        replay_scene(&sample, h->frames, h->sand, h->copied - 1);
        if (memcmp(&sample, after, sizeof sample)) {
            return fail(g, "recorded blast");
        }
        replay_scene(&sample, h->frames, h->sand, h->copied - 9);
        if (memcmp(&sample, before, sizeof sample)) {
            return fail(g, "future marks after seek");
        }
        printf("Sand rewind passed at tick %u with %u contacts and %zu bytes for %d frames\n", impact,
               after->sandHistory.sequence, replay_sand_bytes(h->sand), h->copied);
        free(before);
        free(after);
        fw_game_exit(g, 0);
    }
}

void presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    if (a->online) { online_presented(g, info); return; }
    if (!a->scripted || !info.width || !info.height) {
        return;
    }
    if (getenv("LC_REWIND_TEST")) {
        rewind_test(g, getenv("LC_REWIND_TEST"));
        if (!getenv("LC_CAPTURE_DIR")) {
            return;
        }
    }
    if (a->measuring) {
        printf("present %d %.3f\n", a->clock, (SDL_GetTicksNS() - a->probeStart) * 1e-6);
    }
    if (getenv("LC_REVIEW_GAME")) {
        if (getenv("LC_REVIEW_SAND_REWIND")) {
            return sand_rewind_test(g);
        }
        if (getenv("LC_REVIEW_PROFILE")) {
            uint64_t now = SDL_GetTicksNS();
            const fw_physics_timing_t *p = fw_game_physics_timing(g);
            if (a->probeStart && a->screen == LIVE) {
                printf("frame %u %.4f %.4f %.4f %u %u %u %.4f %u %u %u\n", a->round.tick,
                       (now - a->probeStart) * 1e-6, p->solve_ns * 1e-6, p->cpu_ns * 1e-6, a->scene.props,
                       a->scene.copies, a->scene.burstCount, a->probeDolls * 1e-6, a->scene.sand.sequence,
                       a->scene.falling, a->round.seed);
                a->probeDolls = 0;
            }
            a->probeStart = now;
        }
        bool ready = getenv("LC_REVIEW_INTRO") ? (a->screen == COUNTDOWN && a->intro)
                                               : (a->screen == LIVE && a->round.tick == review_tick());
        if (getenv("LC_REVIEW_PRACTICE")) {
            ready = a->screen == HOW &&
                    (getenv("LC_REVIEW_STEPS") ? a->round.tick == review_tick() : a->clock == 5);
        }
        if (getenv("LC_REVIEW_PAUSE")) {
            ready = a->screen == PAUSED && a->script == review_hover_ticks();
        }
        if (getenv("LC_REVIEW_RESULT")) {
            ready = a->screen == RESULT;
        }
        if (getenv("LC_REVIEW_CATALOG")) {
            ready = a->screen == BROWSE && a->clock == (getenv("LC_REVIEW_REFOCUS") ? 6 : 4);
        }
        if (getenv("LC_REVIEW_COUNTDOWN")) {
            ready = a->screen == COUNTDOWN && !a->intro;
        }
        if (!ready) {
            return;
        }
        if (getenv("LC_REVIEW_EFFECTS")) {
            printf("effects volumes=%u dropped=%u decals=%u particles=%u pending=%u\n", info.volumes_drawn,
                   info.volumes_dropped, fw_decals_count(g->level), fw_particles_count(g->level),
                   info.layer_pending);
        }
    }
    const char *path = getenv("LC_CAPTURE_DIR");
    if (getenv("LC_OWNERSHIP_CASES")) {
        bool ownership_presented(fw_game_t *, fw_frame_info_t);
        if (!ownership_presented(g, info)) {
            return;
        }
    }
    if (getenv("LC_SURFACE_CASES")) {
        bool surface_cases_presented(fw_game_t *, fw_frame_info_t);
        if (!surface_cases_presented(g, info)) {
            return;
        }
    }
    if (getenv("LC_INPUT_CASES")) {
        bool input_cases_presented(fw_game_t *, fw_frame_info_t);
        if (!input_cases_presented(g, info)) {
            return;
        }
    }
    if (getenv("LC_PREGAME_CASES") && a->script > 6) {
        return;
    }
    if (getenv("LC_FLOW") && a->clock > 23 && a->clock % 30 && !a->script) {
        return;
    }
    if (!path) {
        return;
    }
    size_t n = 4 * info.width * info.height;
    unsigned char *rgba = malloc(n);
    if (rgba && fw_renderer_read_capture(g->renderer, info.width, info.height, rgba, n)) {
        char file[720];
        SET(file, "%s/%02d-%u-%u.rgba", path, a->clock, info.width, info.height);
        FILE *f = fopen(file, "wb");
        if (f) {
            fwrite(rgba, 1, n, f);
            fclose(f);
        }
    }
    free(rgba);
}
