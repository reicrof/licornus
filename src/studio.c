#include "asset_file.h"
#include "studio.h"
#include "face.h"

static void clear_motion(Studio *s) {
    studio_end_physics(s);
    free(s->current.binding.tracks);
    free(s->current.clip.tracks);
    s->current = (Bound){0};
    memset(&s->watch, 0, sizeof s->watch);
    s->embedded = NULL;
    s->pose = NULL;
    s->solved = NULL;
    s->clip = -1;
    s->duration = s->time = 0;
    s->playing = false;
    s->keys = 0;
}
void studio_close(App *a) {
    Studio *s = a->studio;
    if (!s) {
        return;
    }
    clear_motion(s);
    model_close(&s->file);
    fw_alloc_release(s->scratch);
    for (int i = 0; i < s->modelsCount; i++) {
        free(s->models[i].parts);
    }
    free(s->models);
    free(s->sources);
    free(s->clips);
    free(s);
    a->studio = NULL;
}
static void frame(Studio *s) {
    s->view = (Orbit){.zoom = .91f};
    s->pan = .025f;
    s->view.yaw = .38f;
    s->view.pitch = -.12f;
    StudioModel *m = &s->models[s->model];
    if (m->kind == ST_PROP) {
        fw_vec3_t size = fw_sub(m->max, m->min);
        float height = 1.78f * size.y / fmaxf(.01f, fmaxf(size.y, fmaxf(size.x, size.z)));
        s->view.yaw = 1.02f;
        s->view.pitch = height < .33f ? -.80f : -.40f;
        s->pan = .5f * height - .66f;
        s->view.zoom = .85f;
    }
    if (m->expression) {
        s->view.zoom = .267f;
        s->pan = .82f;
        s->view.yaw = .125f;
        s->view.pitch = -.035f;
    }
    if (m->field) {
        s->view.zoom = .46f;
        s->pan = .76f;
    }
    if (s->editingDecals) {
        bool face = s->layer == DECAL_FACE;
        s->view.yaw = .09f;
        s->view.pitch = -.03f;
        s->pan = face ? .81f : .42f;
        s->view.zoom = face ? .31f : .41f;
    }
}
// In a checkout, authoring tools write outside the staged app. Installed
// games always own their files, even if the checkout has the same game ID.
const char *studio_clip_path(const Studio *s, const StudioMotion *entry, char source[640],
                             bool wasAuthored) {
    if (!s->sourceTree || !strncmp(entry->path, "installed/", 10)) {
        return entry->path;
    }
    if (!strcmp(entry->owner, "licornus")) {
        snprintf(source, 640, "../../../assets/animations/%s.clip", entry->name);
    } else {
        snprintf(source, 640, "../../../games/%s/assets/animations/%s.clip", entry->owner, entry->name);
    }
    SDL_PathInfo authored, staged;
    if (!SDL_GetPathInfo(source, &authored)) {
        // Editors sometimes unlink before renaming. Avoid rolling back to
        // an older build while an authored file is temporarily missing.
        return wasAuthored ? source : entry->path;
    }
    return !SDL_GetPathInfo(LC_FILE(entry->path), &staged) || authored.modify_time >= staged.modify_time
               ? source : entry->path;
}

// Build a complete replacement before releasing the tracks used by the viewport.
bool studio_read_motion(Bound *dest, const Avatar *v, const StudioMotion *entry, const char *path,
                        char *why, size_t size) {
    Bound next = {0};
    snprintf(why, size, "Unreadable animation");
    bool shared = !strcmp(entry->owner, "licornus");
    if (!(shared ? humanoid_load_clip(&next.clip, entry->name, path)
                 : clip_load(&next.clip, entry->owner, entry->name, path))) {
        return false;
    }
    snprintf(why, size, "Unable to bind animation");
    if (!clip_validate(&next.clip, v->rig, why, size) ||
        !clip_bind(&next.binding, &next.clip, v->rig, v->motion)) {
        free(next.clip.tracks);
        return false;
    }
    free(dest->binding.tracks);
    free(dest->clip.tracks);
    *dest = next;
    dest->binding.clip = &dest->clip;
    return true;
}

// Only the selected loose clip needs polling. Compare contents so an atomic
// replacement with the same length and timestamp still updates the preview.
static uint64_t clip_stamp(const char *path) {
    size_t size;
    void *bytes = lc_read(path, &size);
    if (!bytes) {
        return 0;
    }
    uint64_t stamp = ((uint64_t)size << 32) | SDL_crc32(0, bytes, size);
    free(bytes);
    return stamp;
}

static bool refresh_motion(App *a, bool initial) {
    Studio *s = a->studio;
    const StudioMotion *entry = &s->clips[s->clip];
    char source[640], why[192];
    const char *path = studio_clip_path(s, entry, source, s->watch.authored);
    s->watch.authored = path == source;
    uint64_t stamp = clip_stamp(path);
    s->watch.ticks = RATE / 5;
    if (!initial) {
        // Wait for two identical reads so a save in progress is not published.
        if (stamp != s->watch.observed) {
            s->watch.observed = stamp;
            return false;
        }
        if (stamp == s->watch.attempted) {
            return !s->watch.rejected;
        }
    }
    s->watch.observed = s->watch.attempted = stamp;
    if (!studio_read_motion(&s->current, a->avatar, entry, path, why, sizeof why)) {
        s->watch.rejected = s->error = true;
        SET(s->notice, "%.47s: %.145s%s", entry->name, why,
            s->current.binding.clip ? ". Keeping previous motion" : "");
        return false;
    }
    float phase = s->duration > 0 ? s->time / s->duration : 0;
    s->duration = s->current.clip.duration;
    s->time = phase * s->duration;
    s->keys = s->current.clip.frames;
    s->shapeCount = 0;
    s->aim.valid = false;
    s->animatedStep = false;
    s->watch.rejected = false;
    if (!initial) {
        SET(s->notice, "Reloaded %s", entry->name);
        s->error = false;
        s->noticeTicks = 2 * RATE;
    }
    return true;
}

static void select_motion(App *a, int index) {
    Studio *s = a->studio;
    Avatar *v = a->avatar;
    if (index < 0 || index >= s->clipCount || !v->rig) {
        return;
    }
    clear_motion(s);
    s->clip = index;
    if (s->file.writable) {
        s->notice[0] = 0;
        s->error = false;
    }
    StudioMotion *entry = s->clips + index;
    if (entry->embedded) {
        s->embedded = fw_rig_clip(v->rig, entry->name);
        if (!s->embedded) {
            SET(s->notice, "Missing embedded clip");
            s->error = true;
            return;
        }
        s->duration = s->embedded->duration;
        s->keys = s->embedded->frames;
    } else if (!refresh_motion(a, true)) {
        return;
    }
    s->playing = s->keys > 1;
}
static int shared_row(const Studio *s, const char *name) {
    for (int i = 0; i < s->localCount; ++i) {
        const StudioMotion *c = &s->sources[i];
        if (name && !strcmp(c->owner, "licornus") && !strcmp(c->name, name)) {
            return i;
        }
    }
    return -1;
}

static void set_clips(App *a, int previous) {
    Studio *s = a->studio;
    const fw_rig_t *rig = a->avatar[0].rig;
    // Move the whole record, so playback, the label and export always agree.
    // Only the two shared rows change when switching outfits.
    int base = s->walkRow, alt = s->femaleWalkRow;
    if (!s->finalView && base >= 0 && alt >= 0) {
        bool female = s->models[s->model].kind == ST_OUTFIT && s->fit == FIT_FEMALE;
        if (previous == alt && strcmp(s->clips[base].name, s->sources[female ? alt : base].name)) {
            previous = base;
        }
        s->clips[base] = s->sources[female ? alt : base];
        s->clips[alt] = s->sources[female ? base : alt];
    }
    s->clipCount = s->finalView ? 0 : s->localCount;
    int n = fw_rig_clip_count(rig);
    if (n > 0) {
        StudioMotion *more = realloc(s->clips, sizeof(*more) * (s->localCount + n));
        if (!more) {
            s->error = true;
            SET(s->notice, "Cannot allocate animation list");
            return;
        }
        s->clips = more;
        for (int i = 0; i < n; i++) {
            const fw_animation_clip_t *c = fw_rig_clip_at(rig, i);
            if (!c || (!strcmp(c->name, "Rest pose") && n == 1 && !s->file.existing)) {
                continue;
            }
            if (!strcmp(c->name, "Rest pose") && n == 1 && !s->finalView) {
                continue;
            }
            StudioMotion *e = &s->clips[s->clipCount++];
            *e = (StudioMotion){.embedded = true};
            SET(e->name, "%s", c->name);
            SET(e->target, "%s", c->name);
            SET(e->owner, "Embedded");
        }
    }
    if (previous < 0 || previous >= s->clipCount) {
        previous = 0;
    }
    s->firstClip = (int)fmaxf(0, previous + 1 - fmaxf(1, s->layout.motions.rows));
    if (s->clipCount) {
        select_motion(a, previous);
    }
}

static void select_model(fw_game_t *g, int index, bool finalView) {
    App *a = g->state;
    Studio *s = a->studio;
    if (index < 0 || index >= s->modelsCount) {
        return;
    }
    int previous = s->clip;
    if (s->finalView || finalView) {
        previous = 0;
    }
    clear_motion(s);
    release(g);
    s->notice[0] = 0;
    s->error = false;
    s->clipCount = s->firstClip = 0;
    s->model = index;
    StudioModel *m = s->models + index;
    if (s->finalView && !finalView && s->localCount) {
        memcpy(s->clips, s->sources, sizeof(*s->clips) * s->localCount);
    }
    s->finalView = finalView;
    if (finalView || m->kind != ST_OUTFIT) {
        s->editingDecals = false;
    }
    if (m->expression) {
        s->layer = DECAL_FACE;
    }
    frame(s);
    if (m->kind == ST_PROP) {
        model_close(&s->file);
        if (!m->library && g->renderer) {
            m->library = fw_renderer_load_parts(g->renderer, m->path);
        }
        if (g->renderer && !m->library) {
            SET(s->notice, "Unable to load prop library");
            s->error = true;
        }
        return;
    }
    if (!model_open(&s->file, m->path, s->folder, s->notice, sizeof s->notice)) {
        s->error = true;
    }
    Appearance look = a->profile.look;
    look.value[BODY] = s->fit;
    if (m->outfit >= 0) {
        look.value[OUTFIT] = m->outfit;
        look.value[HAT] = 0;
    }
    if (m->field) {
        look.value[HAT] = 4;
        look.value[BEARD] = look.value[MOUSTACHE] = 0;
        if (m->field == HAIR) {
            look.value[HAT] = 0;
        }
        look.value[OUTFIT] = 0;
        if (m->field == BEARD || m->field == MOUSTACHE) {
            look.value[HAIR] = 0;
        }
        look.value[m->field] = m->part;
    }
    if (m->expression && !finalView) {
        if (!face_available(m->name)) {
            s->error = true;
            SET(s->notice, "Missing or invalid expression %.31s", m->name);
        }
        look.value[HAT] = 4;
        a->avatar[0].faces.count = 1;
        SET(a->avatar[0].faces.id[0], "%.31s", m->name);
    }
    const char *path = m->kind == ST_BASE ? m->path : NULL;
    if (finalView) {
        path = s->file.path;
    }
    a->avatars = 1;
    if (!avatar_load(g, a->avatar, path, &look, palette[look.value[PLAYER_COLOR]])) {
        release(g);
        SET(s->notice, "Model unavailable. Pick another model.");
        s->error = true;
        return;
    }
    set_clips(a, previous);
}
void studio_open(fw_game_t *g) {
    App *a = g->state;
    if (a->studio || a->screen != HOME) {
        return;
    }
    Studio *s = a->studio = calloc(1, sizeof(Studio));
    if (!s) {
        report(a, NULL, "Insufficient memory for Model Studio");
        return;
    }
    s->sourceTree = SDL_GetPathInfo("../.licornus-build", NULL) &&
                    SDL_GetPathInfo("../../../include/licornus/game.h", NULL);
    s->scratch = fw_alloc_create("studio scratch", 192u << 20, 0);
    s->loop = s->grid = true;
    s->draft = a->decals;
    s->logo = a->profile.value[LOGO] ? a->profile.value[LOGO] : 1;
    s->speed = 1;
    s->clip = -1;
    s->fit = a->profile.value[BODY];
    s->layout.library.rows = 10;
    s->layout.motions.rows = 12;
    if (!studio_discover(a)) {
        studio_close(a);
        report(a, NULL, "Cannot load model library or export path");
        return;
    }
    if (s->localCount) {
        s->sources = malloc(s->localCount * sizeof(*s->sources));
        if (!s->sources) {
            studio_close(a);
            return;
        }
        memcpy(s->sources, s->clips, s->localCount * sizeof(*s->sources));
    }
    s->walkRow = shared_row(s, "walk");
    s->femaleWalkRow = shared_row(s, avatar_variant(FIT_FEMALE, "walk"));
    a->screen = STUDIO;
    a->widgets.count = 0;
    a->widgets.pressed = 0;
    a->scene = (LcScene){0};
    select_model(g, 0, false);
}
static void merge(App *a, int i) {
    Studio *s = a->studio;
    if (s->finalView || i < 0 || i >= s->clipCount || s->clips[i].embedded || !s->file.writable) {
        return;
    }
    if (model_contains(&s->file, s->clips[i].target)) {
        return;
    }
    if (s->clip != i) {
        select_motion(a, i);
    }
    if (!refresh_motion(a, false)) {
        if (!s->watch.rejected) {
            SET(s->notice, "Animation is changing. Wait for the preview to reload.");
            s->noticeTicks = 2 * RATE;
        }
        return;
    }
    s->error = !model_merge(&s->file, &s->current.clip, s->clips[i].target, s->notice, sizeof s->notice);
    if (!s->error) {
        const char *file = strrchr(s->file.path, '/');
        SET(s->notice, "Saved %s    /    %s%s    /    %d embedded", s->clips[i].target,
            getenv("LICORNUS_EXPORT_DIR") ? "" : "exports/", file ? file + 1 : "model.glb", s->file.count);
        s->noticeTicks = 4 * RATE;
        printf("Saved %s in %s\n", s->clips[i].target, s->file.path);
    }
}
static void seek(Studio *s, float t) {
    if (!s->duration) {
        return;
    }
    studio_end_physics(s);
    s->playing = false;
    s->time = lc_clamp(t, 0, s->duration);
}
static void adjust(Studio *s, int field, float value) {
    s->draft.layer[s->layer].v[field] = lc_clamp(value, decal_low[field], decal_high[field]);
    *s->notice = 0;
}
static void select_art(fw_game_t *g, int dir) {
    App *a = g->state;
    Studio *s = a->studio;
    if (s->layer == DECAL_LOGO) {
        int count = limits[LOGO] - 1;
        s->logo = (s->logo - 1 + dir + count) % count + 1;
        return;
    }
    int count = s->modelsCount - s->faceStart;
    if (!count || !a->avatars) {
        return;
    }
    int idx = 0;
    while (idx < count && strcmp(s->models[s->faceStart + idx].name, a->avatar[0].faces.id[0])) {
        idx++;
    }
    idx = (idx + dir + count) % count;
    if (!wardrobe_expression(g, a->avatar, s->models[s->faceStart + idx].name)) {
        s->error = true;
        SET(s->notice, "Unable to load expression");
        return;
    }
    if (s->tab == 2) {
        s->model = s->faceStart + idx;
        int rows = s->layout.library.rows;
        s->firstModel = s->faceStart + lc_clamp(idx - rows / 2, 0, fmaxf(0, count - rows));
    }
}
static void scrub(Studio *s, float x) {
    fw_ui_rect_t r = s->layout.ruler;
    if (r.w <= 0) {
        return;
    }
    float t = lc_clamp((x - r.x) / r.w, 0, 1);
    // Snap only on the key track. The ruler keeps continuous scrubbing.
    if (s->keys > 1 && s->keys <= STUDIO_KEY_LIMIT && fabsf(s->mouseY - s->layout.keyY) <= 8) {
        float key = roundf(t * (s->keys - 1)) / (s->keys - 1);
        if (fabsf(key - t) * r.w <= 6) {
            t = key;
        }
    }
    seek(s, s->duration * t);
}

static void move_scrollbar(Studio *s, float y) {
    bool left = s->scrollDrag == ST_SCROLL_MODEL;
    StudioScroll bar = left ? s->layout.library : s->layout.motions;
    if (bar.height <= bar.length) {
        return;
    }
    int start = left ? library_start(s, s->tab) : 0;
    int end = left ? library_start(s, s->tab + 1) : s->clipCount;
    int index = start + fw_ui_scroll_index((fw_ui_rect_t){0, bar.top, 12, bar.height}, y - s->scrollGrab,
                                           bar.rows, end - start);
    if (left) {
        s->firstModel = index;
    } else {
        s->firstClip = index;
    }
}

void studio_action(fw_game_t *g, int code, int arg) {
    App *a = g->state;
    Studio *s = a->studio;
    if (!s) {
        return;
    }
    int first = library_start(s, s->tab), last = library_start(s, s->tab + 1);
    switch (code) {
    case ST_DECALS:
        s->placing = false;
        s->drag = 0;
        if (!s->editingDecals && (s->finalView || s->models[s->model].kind != ST_OUTFIT)) {
            s->tab = s->firstModel = 0;
            select_model(g, 1, false);
        }
        s->editingDecals = !s->editingDecals && a->avatars;
        frame(s);
        break;
    case ST_LAYER:
        s->layer = arg;
        *s->notice = 0;
        frame(s);
        break;
    case ST_ART:
        select_art(g, arg);
        break;
    case ST_ADJUST: {
        int field = abs(arg) - 1;
        if (field >= 0 && field < DECAL_FIELDS) {
            adjust(s, field, s->draft.layer[s->layer].v[field] + (arg < 0 ? -1 : 1) * decal_step[field]);
        }
        break;
    }
    case ST_DRAG:
        s->drag = arg + 1;
        s->mouseX = a->mouseX;
        break;
    case ST_RESET:
        s->draft.layer[s->layer] = default_decals.layer[s->layer];
        *s->notice = 0;
        break;
    case ST_SAVE:
        if (a->testing && (!getenv("LICORNUS_DECALS") || !*getenv("LICORNUS_DECALS"))) {
            break;
        }
        s->error = !decals_save(&s->draft);
        if (s->error) {
            SET(s->notice, "Could not write %.180s", decal_path());
        } else {
            a->decals = s->draft;
            SET(s->notice, "Saved both placements to %.180s", decal_path());
            s->noticeTicks = 4 * RATE;
            printf("Saved decal placements in %s\n", decal_path());
        }
        break;
    case ST_BACK:
        leave(g);
        if (!a->testing) {
            fprintf(stderr, "Licornus: returned from Model Studio to Home.\n");
        }
        a->widgets.count = 0;
        a->widgets.pressed = 0;
        return;
    case ST_TAB:
        s->clipFocus = false;
        if (arg < 0 || arg > 2 || library_start(s, arg) >= library_start(s, arg + 1)) {
            break;
        }
        s->tab = arg;
        s->firstModel = library_start(s, arg);
        select_model(g, s->firstModel + (s->editingDecals && arg == 0), false);
        break;
    case ST_MODEL:
        s->clipFocus = false;
        select_model(g, arg, false);
        break;
    case ST_FIT: {
        if (arg == s->fit) {
            break;
        }
        bool resume = s->duration > 0 && !s->falling && !s->drop && !s->rise.active;
        float phase = resume ? s->time / s->duration : 0;
        bool playing = s->playing;
        s->fit = arg;
        select_model(g, s->model, false);
        if (resume && s->duration > 0) {
            s->time = phase * s->duration;
            s->playing = playing;
        }
        break;
    }
    case ST_CLIP:
        s->clipFocus = true;
        select_motion(a, arg);
        break;
    case ST_MERGE:
        merge(a, arg);
        break;
    case ST_FINAL:
        if (s->file.existing || s->finalView) {
            select_model(g, s->model, !s->finalView);
        }
        break;
    case ST_HOME:
        seek(s, 0);
        break;
    case ST_PLAY:
        if (!s->falling && !s->drop && !s->rise.active) {
            if (!s->duration) {
                break;
            }
            if (s->time >= s->duration) {
                s->time = 0;
            }
        }
        s->playing = !s->playing;
        break;
    case ST_STEP: {
        int steps = s->keys > 1 ? (int)s->keys - 1 : 1;
        float key = s->time * steps / fmaxf(s->duration, 1e-6f);
        seek(s, (arg > 0 ? floorf(key + .0001f) + 1 : ceilf(key - .0001f) - 1) * s->duration / steps);
        break;
    }
    case ST_SPEED:
        s->speed = s->speed >= 2 ? .25f : s->speed * 2;
        break;
    case ST_LOOP:
        s->loop = !s->loop;
        break;
    case ST_GRID:
        s->grid = !s->grid;
        break;
    case ST_PLAYGROUND:
        playground_start(g, a->lab.bots);
        return;
    case ST_COLLISIONS:
        s->colliders = !s->colliders;
        break;
    case ST_BONES:
        s->bones = !s->bones;
        break;
    case ST_FRAME:
        frame(s);
        break;
    case ST_RAGDOLL:
        if (s->falling || s->drop || s->rise.active || s->dolls.world) {
            studio_end_physics(s);
            s->playing = false;
        } else if (a->avatars) {
            s->drop = s->playing = true;
        }
        break;
    case ST_STAND:
        if (a->avatars && s->falling && s->actor.id.value && !s->rise.active) {
            s->rise.requested = true;
        }
        break;
    case ST_TOOLS:
        if (a->avatars) {
            fw_ui_dropdown_open(&s->tools, s->laser, 2);
        }
        break;
    case ST_KICK:
        if (a->avatars) {
            s->aiming = !s->aiming && studio_bind_physics(s, a->avatar->rig);
        }
        break;
    case ST_AXIS:
        s->view.yaw = arg == 0 ? -LC_PI * .5f : 0;
        s->view.pitch = arg == 1 ? -LC_PI * .5f + .001f : 0;
        break;
    case ST_SCROLL_MODEL:
    case ST_SCROLL_CLIP: {
        bool left = code == ST_SCROLL_MODEL;
        StudioScroll bar = left ? s->layout.library : s->layout.motions;
        if (!arg) {
            if (bar.height <= bar.length) {
                break;
            }
            s->scrollDrag = code;
            float offset = a->mouseY - bar.thumb;
            s->scrollGrab = offset >= 0 && offset < bar.length ? offset : bar.length * .5f;
            move_scrollbar(s, a->mouseY);
        } else if (left) {
            s->firstModel = lc_clamp(s->firstModel + arg, first, fmaxf(first, last - bar.rows));
        } else {
            s->firstClip = lc_clamp(s->firstClip + arg, 0, fmaxf(0, s->clipCount - bar.rows));
        }
        break;
    }
    case ST_SEEK:
        s->scrub = true;
        s->mouseY = a->mouseY;
        scrub(s, a->mouseX);
        break;
    case ST_ORBIT:
        orbit_begin(&s->view, 1, a->mouseX, a->mouseY);
        break;
    }
}
// Skip a detached skin unless the ray passes near one of its solved joints.
// The final hit always uses the actual skinned mesh, including the wardrobe.
static bool near_limb(fw_pick_ray_t ray, const fw_ragdoll_snapshot_t *pose) {
    for (unsigned i = 0; i < pose->count; i++) {
        fw_vec3_t delta = fw_sub(pose->parts[i].position, ray.origin);
        float along = fw_dot(delta, ray.direction);
        fw_vec3_t cross = fw_sub(delta, fw_scale(ray.direction, along));
        if (along > 0 && fw_dot(cross, cross) < .45f * .45f) {
            return true;
        }
    }
    return false;
}

int studio_target(App *a, float x, float y, fw_vec3_t *point, fw_vec3_t *direction) {
    Studio *s = a->studio;
    if (!s->actor.form || !s->solved || s->camera.viewport.width <= 0) {
        return -1;
    }
    fw_pick_ray_t ray = fw_view_screen_ray(&s->camera, x, y);
    // Reuse hover for a stationary pose or the following click at the same pixel.
    if (!s->aim.valid || memcmp(&s->aim.ray, &ray, sizeof ray)) {
        fw_surface_hit_t hit = {0};
        s->aim.form = s->actor.form;
        s->aim.limb = (fw_ragdoll_id_t){0};
        avatar_pick(a->avatar, ray, -1, s->instance, s->solved, &hit);
        if (!s->laser) {
            for (unsigned i = 0; i < s->dolls.count && i < LC_REGION_COUNT; ++i) {
                if (!near_limb(ray, a->fallFrame.limb + i)) {
                    continue;
                }
                if (avatar_pick(a->avatar, ray, -1, s->pieces[i].instance, s->pieces[i].skin, &hit)) {
                    const Limb *p = &s->dolls.limb[s->dolls.count - i - 1];
                    s->aim.form = s->dolls.forms[0][BODY_LAYOUTS + p->region];
                    s->aim.limb = p->id;
                }
            }
        }
        s->aim.region = doll_pick(a->avatar->rig, s->aim.form, &hit, &s->aim.part);
        s->aim.point = hit.point;
        s->aim.ray = ray;
        s->aim.valid = true;
    }
    if (point) {
        *point = s->aim.point;
    }
    if (direction) {
        *direction = ray.direction;
    }
    return s->aim.part;
}

static void target_body(App *a, const fw_game_event_t *e) {
    Studio *s = a->studio;
    fw_vec3_t point, direction;
    int part = studio_target(a, e->x, e->y, &point, &direction);
    if (part < 0) {
        SET(s->notice, "Missed the model. Aim at a highlighted limb.");
        s->noticeTicks = RATE;
        return;
    }
    if (s->cut || s->kick) {
        return;
    }
    if (s->laser) {
        int region = s->aim.region;
        if (region < 0) {
            SET(s->notice, "Laser targets arms, legs and the head.");
            s->noticeTicks = RATE * 2;
            return;
        }
        s->region = (LcRegion)region;
        s->impulse = fw_scale(direction, .85f);
        s->cut = true;
    } else {
        s->contact = point;
        s->hitPart = part;
        s->hitLimb = s->aim.limb;
        s->hitName = s->aim.form->names[part];
        float power = s->hitLimb.value ? .25f : 1;
        s->impulse = fw_scale(fw_add(fw_scale(direction, 49), fw_vec3(0, 58, 0)), power);
        s->kick = true;
    }
    s->playing = true;
    s->error = false;
    s->markerTicks = 0;
    s->noticeTicks = 0;
    *s->notice = 0;
}
// A miss leaves the previous placement intact. Ignore hair, hats and accessories.
static bool place_decal(App *a, const fw_game_event_t *e) {
    Studio *s = a->studio;
    fw_surface_hit_t best = {0};
    if (s->camera.viewport.width <= 0 || s->camera.viewport.width <= 0 ||
        !avatar_pick(a->avatar, fw_view_screen_ray(&s->camera, e->x, e->y), s->layer, s->instance,
                     s->solved, &best)) {
        return false;
    }
    adjust(s, DX, best.bind_point.x);
    adjust(s, DY, best.bind_point.y);
    adjust(s, DZ, best.bind_point.z);
    return true;
}
static void choose_tool(App *a, bool laser) {
    Studio *s = a->studio;
    s->tools.open = false;
    s->laser = laser;
    s->aim.valid = false;
    s->markerTicks = 0;
    s->aiming = a->avatars && studio_bind_physics(s, a->avatar->rig);
}

void studio_input(fw_game_t *g, const fw_game_event_t *e, uint64_t click) {
    App *a = g->state;
    Studio *s = a->studio;
    if (s->tools.open) {
        // The popup owns pointer capture while open, including outside clicks.
        a->widgets.pressed = 0;
        if (e->type == FW_GAME_FOCUS_LOST) {
            s->tools.open = false;
        } else if (e->type == FW_GAME_KEY_DOWN) {
            if (e->key == FW_KEY_UP || e->key == FW_KEY_DOWN) {
                fw_ui_dropdown_step(&s->tools, e->key == FW_KEY_DOWN ? 1 : -1, 2);
            } else if (e->key == FW_KEY_RETURN) {
                choose_tool(a, s->tools.focus == 1);
            } else if (e->key == FW_KEY_ESCAPE) {
                s->tools.open = false;
            }
        } else if (e->type == FW_GAME_POINTER_MOVE || e->type == FW_GAME_POINTER_DOWN ||
                   e->type == FW_GAME_POINTER_UP) {
            int choice =
                fw_ui_dropdown_pointer(&s->tools, s->layout.toolField, 2, a->mouseX, a->mouseY,
                                       e->type == FW_GAME_POINTER_DOWN, e->type == FW_GAME_POINTER_UP);
            if (choice >= 0) {
                choose_tool(a, choice == 1);
            }
        }
        return;
    }
    if (e->type == FW_GAME_FOCUS_LOST || e->type == FW_GAME_POINTER_UP) {
        s->drag = s->scrollDrag = 0;
        s->placing = s->scrub = false;
        s->view.button = 0;
        if (click) {
            studio_action(g, (int)(click >> 32), (int32_t)click);
        }
        return;
    }
    if (e->type == FW_GAME_KEY_DOWN) {
        bool clips = s->clipCount && !s->editingDecals;
        if (clips && e->key == FW_KEY_TAB && !e->repeat) {
            s->clipFocus = !s->clipFocus;
            return;
        }
        if (clips && !e->shift && (e->key == FW_KEY_LEFT || e->key == FW_KEY_RIGHT)) {
            s->clipFocus = e->key == FW_KEY_RIGHT;
            return;
        }
        bool right = clips && s->clipFocus;
        int start = right ? 0 : library_start(s, s->tab);
        int count = right ? s->clipCount : library_start(s, s->tab + 1) - start;
        int selected = right ? s->clip : s->model - start;
        int rows = right ? s->layout.motions.rows : s->layout.library.rows;
        int top = right ? s->firstClip : s->firstModel - start;
        if (fw_ui_list_event(e, count, rows, &selected, &top)) {
            if (right) {
                s->firstClip = top;
                if (selected != s->clip) {
                    select_motion(a, selected);
                }
            } else {
                s->firstModel = top + start;
                if (selected + start != s->model) {
                    select_model(g, selected + start, false);
                }
            }
            return;
        }
        if (e->repeat && e->key != FW_KEY_LEFT && e->key != FW_KEY_RIGHT) {
            return;
        }
        switch (e->key) {
        case FW_KEY_ESCAPE:
            if (s->aiming) {
                s->aiming = false;
                break;
            }
            // fall through
        case FW_KEY_F6:
            studio_action(g, ST_BACK, 0);
            break;
        case FW_KEY_SPACE:
            studio_action(g, ST_PLAY, 0);
            break;
        case FW_KEY_LEFT:
        case FW_KEY_RIGHT:
            studio_action(g, ST_STEP, e->key == FW_KEY_RIGHT ? 1 : -1);
            break;
        case FW_KEY_R:
            studio_action(g, ST_RAGDOLL, 0);
            break;
        case FW_KEY_I:
            if (s->laser) {
                choose_tool(a, false);
            } else {
                studio_action(g, ST_KICK, 0);
            }
            break;
        case FW_KEY_F:
            studio_action(g, ST_FRAME, 0);
            break;
        case FW_KEY_D:
            studio_action(g, ST_DECALS, 0);
            break;
        case FW_KEY_G:
            studio_action(g, ST_GRID, 0);
            break;
        case FW_KEY_B:
            studio_action(g, ST_BONES, 0);
            break;
        case FW_KEY_L:
            studio_action(g, ST_LOOP, 0);
            break;
        }
        return;
    }
    if (e->type == FW_GAME_POINTER_WHEEL) {
        int dir = e->dy > 0 ? -1 : 1;
        fw_ui_rect_t view = s->layout.view;
        if (a->mouseY < view.y || a->mouseY >= view.y + view.h) {
            return;
        }
        if (a->mouseX < view.x) {
            studio_action(g, ST_SCROLL_MODEL, dir * 3);
        } else if (a->mouseX >= view.x + view.w) {
            if (s->editingDecals) {
                for (unsigned i = 0; i < a->widgets.count; i++) {
                    Hit h = ui_hit(&a->widgets.items[i]);
                    if (h.code == ST_DRAG && a->mouseY >= h.y && a->mouseY < h.y + h.h) {
                        studio_action(g, ST_ADJUST, -dir * (h.arg + 1));
                        break;
                    }
                }
            } else {
                studio_action(g, ST_SCROLL_CLIP, dir * 3);
            }
        } else {
            orbit_zoom(&s->view, e->dy);
        }
        return;
    }
    if (e->type != FW_GAME_POINTER_MOVE && e->type != FW_GAME_POINTER_DOWN) {
        return;
    }
    float x = a->mouseX, y = a->mouseY;
    fw_ui_rect_t view = s->layout.view;
    if (e->type == FW_GAME_POINTER_DOWN && e->button == 3 && x >= view.x && x < view.x + view.w &&
        y >= view.y && y < view.y + view.h) {
        if (s->editingDecals && e->shift) {
            s->placing = place_decal(a, e);
        } else {
            orbit_begin(&s->view, 3, x, y);
        }
        return;
    }
    if (e->type == FW_GAME_POINTER_MOVE) {
        if (s->scrollDrag) {
            move_scrollbar(s, y);
        }
        if (s->editingDecals && s->drag) {
            int i = s->drag - 1;
            adjust(s, i,
                   s->draft.layer[s->layer].v[i] +
                       (x - s->mouseX) * decal_step[i] * (e->shift ? .1f : 1.f));
            s->mouseX = x;
        }
        if (s->editingDecals && s->placing) {
            place_decal(a, e);
        }
        if (s->scrub) {
            s->mouseY = y;
            scrub(s, x);
        }
        orbit_move(&s->view, x, y, false);
    } else if (e->button == 1) {
        // Continuous manipulations begin on press. Buttons commit on release.
        Hit h = ui_hit(fw_ui_widgets_hit(&a->widgets));
        if (h.code == ST_ORBIT && s->aiming) {
            a->widgets.pressed = 0;
            target_body(a, e);
            return;
        }
        if (h.code == ST_ORBIT || h.code == ST_SEEK || h.code == ST_DRAG || h.code == ST_SCROLL_MODEL ||
            h.code == ST_SCROLL_CLIP) {
            a->widgets.pressed = 0;
            studio_action(g, h.code, h.arg);
        }
    }
}
static void stage(Studio *s, LcScene *scene) {
    scene->night = true;
    // The first box is the static receiver for ground marks.
    lc_box(scene, 0, -.051f, 0, 180, .10f, 180, 0x52555a);
    // Put a continuous backdrop beyond the grid at every orbit angle.
    float depth = 24;
    LcBox *back = lc_box(scene, s->focus.x + depth * sinf(s->view.yaw), 8,
                         s->focus.z - depth * cosf(s->view.yaw), 100, 64, .12f, 0x555961);
    if (back) {
        back->yaw = -s->view.yaw;
    }
    if (s->grid) {
        // Quarter-metre divisions with the local X and Z axes at the origin.
        for (int i = -32; i <= 32; i++) {
            float d = i * .25f, w = i % 4 ? .006f : .009f;
            unsigned color = i % 4 ? 0x5b5e63 : 0x65696e;
            lc_box(scene, d, -.002f, 0, w, .004f, 18, i ? color : 0x53759f);
            lc_box(scene, 0, -.002f, d, 18, .004f, w, i ? color : 0xa45d59);
        }
    }
}
fw_pose_t *studio_animation_pose(Studio *s, Avatar *v, float time, fw_model_instance_t instance) {
    if (s->current.binding.clip) {
        return clip_pose(&s->current.binding, time, false, instance, s->scratch);
    }
    fw_clip_sample_t sample = {
        .clip = s->embedded ? s->embedded : fw_rig_clip_at(v->rig, 0), .time = time, .weight = 1};
    fw_layers_t *layers = fw_layers_sample(v->motion, &sample, 1, s->scratch);
    return layers ? fw_layers_evaluate(layers, instance, s->scratch) : NULL;
}

void studio_tick(fw_game_t *g) {
    App *a = g->state;
    Studio *s = a->studio;
    Avatar *v = a->avatar;
    if (s->noticeTicks > 0 && --s->noticeTicks == 0 && !s->error) {
        *s->notice = 0;
    }
    fw_alloc_reset(s->scratch);
    s->pose = NULL;
    s->solved = NULL;
    s->instance = s->origin;
    a->scene = (LcScene){0};
    stage(s, &a->scene);
    if (a->avatars && s->clip >= 0 && !s->clips[s->clip].embedded && !s->falling && !s->rise.active &&
        !s->drop && !s->kick && !s->cut && !s->scrub) {
        if (s->watch.ticks) {
            --s->watch.ticks;
        } else {
            refresh_motion(a, false);
        }
    }
    bool release = !s->falling && (s->drop || (s->kick && !s->hitLimb.value) || s->cut);
    if (!release) {
        s->animatedStep = false;
    }
    if (s->playing && s->duration > 0 && !release && !s->falling && !s->rise.active) {
        s->animatedStep = true;
        s->aim.valid = false;
        s->time += FW_TICK_DT * s->speed;
        if (s->time >= s->duration) {
            if (s->loop) {
                s->time = fmodf(s->time, s->duration);
            } else {
                s->time = s->duration;
                s->playing = false;
            }
        }
    }
    if (a->avatars) {
        const fw_pose_t *previous = NULL;
        if (!s->falling) {
            s->pose = s->rise.active ? studio_recovery_pose(a, s->rise.elapsed, &s->instance)
                                     : studio_animation_pose(s, v, s->time, s->instance);
            // Physics and animation share the transport speed. Sample one
            // physics tick back in clip time, never across a scrub or reset.
            if (release && s->animatedStep) {
                if (s->rise.active) {
                    previous = studio_recovery_pose(a, fmaxf(0, s->rise.elapsed - FW_TICK_DT), NULL);
                } else if (s->time >= FW_TICK_DT) {
                    previous = studio_animation_pose(s, v, s->time - FW_TICK_DT, s->instance);
                }
            }
        }
        studio_physics_tick(a, previous);
        studio_shapes(a);
        if (s->pose && s->actor.missing) {
            avatar_hide(s->pose, v, s->actor.missing);
            // Rendering and Impulse use the same solved pose for each loose limb.
            for (unsigned j = 0; j < a->scene.fragments && j < LC_REGION_COUNT; ++j) {
                int root = avatar_region_root(v, a->scene.fragment[j].region);
                fw_pose_t *p = doll_limb_pose(&s->dolls, &a->fallFrame, &a->scene, j, s->scratch,
                                              &s->pieces[j].instance);
                s->pieces[j].skin = p && root >= 0 && fw_pose_collapse(p, root, true)
                                        ? fw_pose_finish(p, s->scratch)
                                        : NULL;
            }
        }
        if (s->pose) {
            s->solved = fw_pose_finish(s->pose, s->scratch);
        }
    }
    fw_vec3_t target = s->focus;
    target.y += s->pan;
    orbit_view(&s->view, &a->scene, target, 4.28f, 0, .76f);
}
void studio_scene(const App *a, fw_scene_draw_t *out, fw_alloc_t *f) {
    const Studio *s = a->studio;
    const StudioModel *m = &s->models[s->model];
    if (m->kind == ST_PROP) {
        if (!m->library || !m->count) {
            return;
        }
        fw_vec3_t ext = fw_sub(m->max, m->min);
        float scale = 1.78f / fmaxf(.01f, fmaxf(ext.y, fmaxf(ext.x, ext.z)));
        fw_vec3_t center = fw_scale(fw_add(m->max, m->min), .5f);
        center.y = m->min.y;
        fw_part_batch_t *parts = fw_alloc_push_struct_array(f, fw_part_batch_t, m->count);
        out->parts.batches = parts;
        for (unsigned k = 0; k < m->count; k++) {
            const fw_part_t *p = fw_part_find(m->library, m->parts[k]);
            if (!p) {
                continue;
            }
            fw_part_pose_t *pose = fw_alloc_push_struct(f, fw_part_pose_t);
            *pose = fw_box_pose(
                (fw_instance_t){.center = fw_scale(center, -scale), .size = {scale, scale, scale}});
            static const unsigned colors[] = {0x1a263b, 0x99b3d4, 0x0fd6b8, 0x141f30, 0xccf2ff};
            parts[out->parts.count++] = (fw_part_batch_t){
                .part = p,
                .poses = pose,
                .count = 1,
                .tint = world_color(m->count == 1 ? 0xffffff : colors[k % ARRAY(colors)])};
        }
    } else if (s->solved && a->avatars) {
        out->models = fw_alloc_push_struct_array(f, fw_model_batch_t, AVATAR_BATCHES);
        draw_avatar(a, a->avatar, out, f, s->instance, s->solved, NULL, &s->draft,
                    s->editingDecals && s->layer == DECAL_LOGO ? s->logo : a->profile.value[LOGO]);
    }
}
