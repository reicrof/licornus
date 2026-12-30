#include "host.h"
#include "studio.h"
#include "body_physics_checks.h"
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
static bool studio_click(fw_game_t *g, int code, int arg) {
    App *a = g->state;
    for (int i = 0; i < a->hitCount; i++) {
        Hit h = a->hits[i];
        if (h.code != code || h.arg != arg) {
            continue;
        }
        fw_game_event_t e = {.type = FW_GAME_POINTER_DOWN,
                             .button = 1,
                             .x = (h.x + h.w * .5f) * a->scale + a->xoff,
                             .y = (h.y + h.h * .5f) * a->scale + a->yoff};
        input(g, &e);
        e.type = FW_GAME_POINTER_UP;
        input(g, &e);
        return true;
    }
    return false;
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
    switch (a->clock) {
    case 2:
        if (!studio_click(g, ST_MODEL, 3)) {
            fail(g, "model selection");
            return;
        }
        studio_action(g, ST_CLIP, 1);
        break;
    case 3:
        if (!s->pose || !studio_click(g, ST_SEEK, 0) || s->playing ||
            fabsf(s->time - .5f * s->duration) > .002f) {
            fail(g, "seek");
            return;
        }
        studio_key(g, FW_KEY_B);
        break;
    case 4:
        studio_key(g, FW_KEY_B);
        studio_key(g, FW_KEY_RIGHT);
        if (s->time <= .5f * s->duration || !studio_click(g, ST_MERGE, 1) || !s->file.existing) {
            fail(g, "first merge");
            return;
        }
        break;
    case 5:
        if (!studio_click(g, ST_MERGE, 0) || s->file.count != 2) {
            fail(g, "second merge");
            return;
        }
        break;
    case 6:
        if (!studio_click(g, ST_FINAL, 0) || !s->finalView || !s->embedded || s->clipCount != 2) {
            fail(g, "reopen merged GLB");
            return;
        }
        break;
    case 7:
        if (!studio_click(g, ST_FINAL, 0) || s->clipCount != s->localCount) {
            fail(g, "restore external library");
            return;
        }
        if (!studio_click(g, ST_RAGDOLL, 0)) {
            fail(g, "physics button");
            return;
        }
        break;
    case 8:
        if (!s->falling || !s->pose) {
            fail(g, s->notice);
            return;
        }
        if (!fw_ragdoll_center(s->world, s->body, &beforeImpulse)) {
            return fail(g, "impulse starting centre");
        }
        if (!studio_click(g, ST_KICK, 0)) {
            fail(g, "impulse button");
            return;
        }
        break;
    case 12: {
        fw_vec3_t p;
        if (!s->world || !fw_ragdoll_center(s->world, s->body, &p) || !isfinite(p.x + p.y + p.z)) {
            return fail(g, "impulse response");
        }
        // Test motion in the impulse direction, independent of the centre height.
        float travel = (p.x - beforeImpulse.x) * cosf(s->yaw) + (p.z - beforeImpulse.z) * sinf(s->yaw);
        printf("Impulse centre %.3f %.3f %.3f, directed travel %.3f m\n", p.x, p.y, p.z, travel);
        if (!isfinite(travel) || travel < .01f) {
            return fail(g, "impulse response");
        }
        break;
    }
    case 15:
        studio_key(g, FW_KEY_R);
        break;
    case 16:
        if (s->world || !s->pose) {
            fail(g, "restore pose");
            return;
        }
        studio_action(g, ST_TAB, 1);
        break;
    case 17:
        studio_action(g, ST_TAB, 0);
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
        if (!s->file.existing || s->file.count != 2) {
            fail(g, "export persistence");
            return;
        }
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
        s->firstModel = s->faceStart + lc_clamp(step % count - 4, 0, fmaxf(0, count - MODEL_ROWS));
        studio_action(g, ST_MODEL, idx);
    }
    if (!a->avatars || !a->avatar[0].model || !s->models[s->model].expression ||
        strcmp(a->avatar[0].faces.id[0], s->models[s->model].name)) {
        fail(g, "missing expression preview");
    }
}
static void inspect(fw_game_t *g) {
    if (getenv("LC_FACES")) {
        inspect_faces(g);
        return;
    }
    if (getenv("LC_STUDIO")) {
        inspect_studio(g);
        return;
    }
    App *a = g->state;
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
            a->bots = 1;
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
        studio_action(g, ST_CLIP, 0);
        studio_action(g, ST_RAGDOLL, 0);
        return;
    }
    Studio *s = a->studio;
    fw_vec3_t p;
    if (!s || !s->falling || !s->pose || !fw_ragdoll_center(s->world, s->body, &p) || !isfinite(p.x) ||
        !isfinite(p.y) || !isfinite(p.z) || p.y < -.1f || p.y > 6) {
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
        if (s->world || s->falling) {
            fail(g, "physics leaked");
            return;
        }
        leave(g);
        fw_game_exit(g, 0);
    }
}

void script_step(fw_game_t *g) {
    App *a = g->state;
    const char *mode = g->launch;
    if (!strcmp(mode, "--studio-test")) {
        studio_check(g);
        return;
    }
    if (a->scripted) {
        inspect(g);
        return;
    }
    if (a->clock == 1) {
        printf("Catalog: %d games\n", a->total);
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
            scan(a);
            if (a->total != count + 1 || !activate(a, count) || !prepare(g, 1)) {
                fail(g, "refresh");
                return;
            }
            leave(g);
            if (!SDL_RenamePath(dest, folder)) {
                fail(g, "remove fixture");
                return;
            }
            scan(a);
            if (a->total != count) {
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
        a->bots = getenv("LC_BOTS") ? lc_clamp(atoi(getenv("LC_BOTS")), 1, 11) : 1;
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
        a->current = found;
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
    if (a->screen == HOW) {
        if (a->round.tick >= 5) {
            if (a->roundTicks || a->best.frames) {
                fail(g, "practice leak");
                return;
            }
            countdown(a);
            a->timer = 2;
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
void presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    if (!a->scripted || !info.width || !info.height) {
        return;
    }
    const char *path = getenv("LC_CAPTURE_DIR");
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
