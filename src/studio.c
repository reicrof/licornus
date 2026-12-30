#include "studio.h"
#include "face.h"

static void clear_motion(Studio *s) {
    studio_end_physics(s);
    free(s->current.binding.tracks);
    free(s->current.clip.tracks);
    s->current = (Bound){0};
    s->embedded = NULL;
    s->pose = NULL;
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
    fw_alloc_release(s->physics);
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
    s->zoom = 1;
    s->pan = 0;
    s->yaw = .34f;
    s->pitch = -.16f;
    StudioModel *m = &s->models[s->model];
    if (m->kind == ST_PROP) {
        fw_vec3_t size = fw_sub(m->max, m->min);
        float height = 1.78f * size.y / fmaxf(.01f, fmaxf(size.y, fmaxf(size.x, size.z)));
        s->yaw = 1.02f;
        s->pitch = height < .33f ? -.80f : -.40f;
        s->pan = .5f * height - .92f;
        s->zoom = .85f;
    }
    if (m->expression) {
        s->zoom = .267f;
        s->pan = .82f;
        s->yaw = .125f;
        s->pitch = -.035f;
    }
    if (m->field) {
        s->zoom = .46f;
        s->pan = .76f;
    }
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
    } else {
        Clip *c = &s->current.clip;
        char why[192] = "Unreadable animation";
        if (!clip_load(c, entry->owner, entry->name, entry->path) ||
            !clip_validate(c, v->rig, why, sizeof why) ||
            !clip_bind(&s->current.binding, c, v->rig, v->motion)) {
            SET(s->notice, "%s", why);
            s->error = true;
            return;
        }
        s->duration = c->duration;
        s->keys = c->frames;
    }
    s->playing = s->keys > 1;
}
static void set_clips(App *a, int previous) {
    Studio *s = a->studio;
    const fw_rig_t *rig = a->avatar[0].rig;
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
    s->firstClip = lc_clamp(previous - MOTION_ROWS + 1, 0, fmaxf(0, s->clipCount - MOTION_ROWS));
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
        // The embedded list occupies its own display order. Restore the
        // untouched registry before presenting the independent tracks again.
        memcpy(s->clips, s->sources, sizeof(*s->clips) * s->localCount);
    }
    s->finalView = finalView;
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
    Profile look = a->profile;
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
    s->physics = fw_alloc_create("studio physics", 32u << 20, 0);
    s->scratch = fw_alloc_create("studio scratch", 192u << 20, 0);
    s->loop = s->grid = true;
    s->speed = 1;
    s->clip = -1;
    s->fit = a->profile.value[BODY];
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
    a->screen = STUDIO;
    a->hitCount = 0;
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
    if (!s->current.binding.clip) {
        return;
    }
    s->error = !model_merge(&s->file, &s->current.clip, s->clips[i].target, s->notice, sizeof s->notice);
    if (!s->error) {
        const char *file = strrchr(s->file.path, '/');
        SET(s->notice, "Saved %s    /    %s%s    /    %d embedded", s->clips[i].target,
            getenv("LICORNUS_EXPORT_DIR") ? "" : "exports/", file ? file + 1 : "model.glb", s->file.count);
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
void studio_action(fw_game_t *g, int code, int arg) {
    App *a = g->state;
    Studio *s = a->studio;
    if (!s) {
        return;
    }
    int first = library_start(s, s->tab), last = library_start(s, s->tab + 1);
    switch (code) {
    case ST_BACK:
        leave(g);
        a->hitCount = 0;
        return;
    case ST_TAB:
        if (arg < 0 || arg > 2 || library_start(s, arg) >= library_start(s, arg + 1)) {
            break;
        }
        s->tab = arg;
        s->firstModel = library_start(s, arg);
        select_model(g, s->firstModel, false);
        break;
    case ST_MODEL:
        select_model(g, arg, false);
        break;
    case ST_FIT:
        s->fit = arg;
        select_model(g, s->model, false);
        break;
    case ST_CLIP:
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
        if (!s->duration) {
            break;
        }
        if (s->falling) {
            studio_end_physics(s);
        }
        if (s->time >= s->duration) {
            s->time = 0;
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
    case ST_BONES:
        s->bones = !s->bones;
        break;
    case ST_FRAME:
        frame(s);
        break;
    case ST_RAGDOLL:
        if (s->falling) {
            studio_end_physics(s);
        } else if (a->avatars) {
            s->drop = true;
        }
        break;
    case ST_KICK:
        if (a->avatars) {
            s->kick = true;
        }
        break;
    case ST_SCROLL_MODEL:
        s->firstModel = lc_clamp(s->firstModel + arg, first, fmaxf(first, last - MODEL_ROWS));
        break;
    case ST_SCROLL_CLIP:
        s->firstClip = lc_clamp(s->firstClip + arg, 0, fmaxf(0, s->clipCount - MOTION_ROWS));
        break;
    case ST_SEEK:
        s->scrub = true;
        seek(s, s->duration * (a->mouseX - 42) / 1196);
        break;
    case ST_ORBIT:
        s->orbit = true;
        s->mouseX = a->mouseX;
        s->mouseY = a->mouseY;
        break;
    }
}
void studio_input(fw_game_t *g, const fw_game_event_t *e) {
    App *a = g->state;
    Studio *s = a->studio;
    if (e->type == FW_GAME_FOCUS_LOST || e->type == FW_GAME_POINTER_UP) {
        s->orbit = s->scrub = false;
        return;
    }
    if (e->type == FW_GAME_KEY_DOWN) {
        if (e->repeat && e->key != FW_KEY_LEFT && e->key != FW_KEY_RIGHT) {
            return;
        }
        switch (e->key) {
        case FW_KEY_ESCAPE:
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
            studio_action(g, ST_KICK, 0);
            break;
        case FW_KEY_F:
            studio_action(g, ST_FRAME, 0);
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
        if (a->mouseX < 268) {
            studio_action(g, ST_SCROLL_MODEL, dir * 3);
        } else if (a->mouseX > 986) {
            studio_action(g, ST_SCROLL_CLIP, dir * 3);
        } else {
            s->zoom = lc_clamp(s->zoom * powf(.87f, e->dy), .2f, 2.5f);
        }
        return;
    }
    if (e->type != FW_GAME_POINTER_MOVE && e->type != FW_GAME_POINTER_DOWN) {
        return;
    }
    float x = a->mouseX = (e->x - a->xoff) / fmaxf(.01f, a->scale);
    float y = a->mouseY = (e->y - a->yoff) / fmaxf(.01f, a->scale);
    if (e->type == FW_GAME_POINTER_MOVE) {
        if (s->scrub) {
            seek(s, s->duration * (x - 42) / 1196);
        }
        if (s->orbit) {
            if (e->shift) {
                s->pan = lc_clamp(s->pan + (y - s->mouseY) * .004f * s->zoom, -1, 1.4f);
            } else {
                s->yaw += (x - s->mouseX) * .009f;
                s->pitch = lc_clamp(s->pitch - (y - s->mouseY) * .006f, -1.42f, .1f);
            }
            s->mouseX = x;
            s->mouseY = y;
        }
    } else if (e->button == 1) {
        for (int k = a->hitCount - 1; k >= 0; k--) {
            Hit h = a->hits[k];
            if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) {
                studio_action(g, h.code, h.arg);
                return;
            }
        }
    }
}
static void stage(Studio *s, LcScene *scene) {
    scene->night = true;
    // Put a continuous backdrop beyond the grid at every orbit angle.
    float depth = 24;
    LcBox *back = lc_box(scene, s->focus.x + depth * sinf(s->yaw), 8, s->focus.z - depth * cosf(s->yaw),
                         100, 64, .12f, 0x27374b);
    if (back) {
        back->yaw = -s->yaw;
    }
    lc_box(scene, 0, -.064f, 0, 180, .10f, 180, 0x2c3e54);
    if (s->grid) {
        for (int i = -30; i <= 30; ++i) {
            float d = i * .5f;
            unsigned color = i % 4 == 0 ? 0x526d89 : 0x3a506a;
            lc_box(scene, d, -.002f, 0, .009f, .004f, 30, color);
            lc_box(scene, 0, -.002f, d, 30, .004f, .009f, color);
        }
        for (int i = 0; i < 96; i++) {
            float x = i * LC_PI / 48, y = (i + 1) * LC_PI / 48;
            lc_beam(scene, .84f * cosf(x), .84f * sinf(x), .84f * cosf(y), .84f * sinf(y), .004f, .009f,
                    .006f, i % 24 < 3 ? 0x70e6cd : 0x52758b);
        }
    }
}
void studio_tick(fw_game_t *g) {
    App *a = g->state;
    Studio *s = a->studio;
    Avatar *v = a->avatar;
    fw_alloc_reset(s->scratch);
    s->pose = NULL;
    s->instance = (fw_model_instance_t){.scale = 1};
    a->scene = (LcScene){0};
    stage(s, &a->scene);
    if (s->playing && s->duration > 0 && !s->drop && !s->kick) {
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
        if (!s->falling) {
            if (s->current.binding.clip) {
                s->pose = clip_pose(&s->current.binding, s->time, false, s->instance, s->scratch);
            } else {
                fw_clip_sample_t sample = {.clip = s->embedded ? s->embedded : fw_rig_clip_at(v->rig, 0),
                                           .time = s->time,
                                           .weight = 1};
                fw_layers_t *l = fw_layers_sample(v->motion, &sample, 1, s->scratch);
                if (l) {
                    s->pose = fw_layers_evaluate(l, s->instance, s->scratch);
                }
            }
        }
        studio_physics_tick(s, v->rig);
    }
    float dist = 4.28f * s->zoom * (s->falling ? 1.27f : 1.f);
    float centerY = s->focus.y + s->pan;
    float flat = dist * cosf(s->pitch);
    lc_camera(&a->scene, s->focus.x - sinf(s->yaw) * flat, centerY - sinf(s->pitch) * dist,
              s->focus.z + cosf(s->yaw) * flat, s->yaw, s->pitch, .76f);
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
            fw_vec3_t colors[] = {
                {.1, .15, .23}, {.6, .7, .83}, {.06, .84, .72}, {.08, .12, .19}, {.8, .95, 1}};
            parts[out->parts.count++] =
                (fw_part_batch_t){.part = p, .poses = pose, .count = 1, .tint = colors[k % ARRAY(colors)]};
        }
    } else if (s->pose && a->avatars) {
        out->models = fw_alloc_push_struct_array(f, fw_model_batch_t, AVATAR_BATCHES);
        draw_avatar(a->avatar, out, f, s->instance, fw_pose_finish(s->pose, f), NULL);
    }
}
