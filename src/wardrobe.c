#include "wardrobe_mesh.h"
#include "studio.h"
#include "catalog_names.h"
// Each fitted appearance uses the exported skeleton and inverse bind matrices.
// Expression changes select a prepared head primitive on that same pose.
const int limits[FIELDS] = {2, 6, 33, 27, 12, 5, 8, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 13, 5, 16};
const unsigned palette[] = {0x44ded0, 0xffcb5c, 0xf37593, 0x9675ff, 0x549aff, 0xff7752, 0x94dc69, 0xf0ebdf,
                            0x313752, 0x893e33, 0x45608a, 0xe29437, 0x38263f, 0x623c30, 0x202236, 0x8096aa};
const char *styles[] = {
    "Casual", "Knight of the Decagon", "Clue", "High Noon Sharpshooter", "High Noon Bandit", "Space Suit"};
static const unsigned skin[] = {0xf6d1b4, 0xe9a375, 0xd78761, 0xb36e4b,
                                0x96543e, 0x743e2c, 0x593325, 0x3e241d};
static uint32_t get32(const void *p) {
    uint32_t n;
    memcpy(&n, p, 4);
    return n;
}
static bool piece(Part *p, const char *format, int first, int second) {
    char name[80], path[128];
    snprintf(name, sizeof name, format, first, second);
    SET(path, "assets/characters/%s.part", name);
    size_t n;
    p->data = lc_read(path, &n);
    if (n >= 8) {
        p->n = get32(p->data);
        p->t = get32(p->data + 4);
        if (p->n && p->t && p->n < 200000 && p->t < 1500000 && n == 8 + 52 * p->n + 4 * p->t) {
            unsigned j = 0;
            for (; j < p->t && get32(p->data + 8 + 52 * p->n + 4 * j) < p->n; j++) {
            }
            if (j == p->t) {
                return true;
            }
        }
    }
    fprintf(stderr, "wardrobe: unavailable %s\n", path);
    free(p->data);
    *p = (Part){0};
    return false;
}
static unsigned char *assemble(Avatar *actor, Profile *profile, uint32_t color, size_t *size) {
    int *v = profile->value;
    int fit = v[BODY];
    FaceStyle style = {.colors = {skin[v[SKIN]], color, palette[v[FABRIC2]], palette[v[FABRIC1]],
                                  palette[v[LEATHER1]], palette[v[METAL1]], 0xeae8ef, palette[v[METAL1]],
                                  palette[v[EYES]], palette[v[METAL2]], palette[v[LEATHER2]],
                                  palette[v[MISC]], palette[v[FABRIC2]], 0xfeffff, palette[v[MISC]],
                                  palette[v[HAIR_COLOR]]},
                       .fit = fit,
                       .stubble = v[BEARD] <= 5 ? v[BEARD] : 0,
                       .mustache = v[MOUSTACHE] == 1};
    unsigned char *doc = NULL;
    Part parts[6] = {0};
    if (!piece(&parts[0], "body%d_%d", v[OUTFIT], fit) && !piece(&parts[0], "body%d_%d", 0, fit)) {
        goto fail;
    }
    if (!piece(&parts[1], "head%d", fit, 0)) {
        goto fail;
    }
    if (v[HAT] == 1) {
        piece(&parts[2], "body6_0", 0, 0);
    } else if (v[HAT] == 3) {
        piece(&parts[2], "helmet", 0, 0);
    } else if (v[HAT] == 0 && (v[OUTFIT] == 3 || v[OUTFIT] == 4)) {
        piece(&parts[2], "hat%d_%d", v[OUTFIT], fit);
    } else if (v[HAT] != 2 && v[HAIR]) {
        piece(&parts[2], "hair%d", v[HAIR], 0);
    }
    if (v[HAT] == 2) {
        piece(&parts[5], "cap", 0, 0);
    }
    if (v[BEARD] > 5) {
        piece(&parts[3], "face%d_%d", fit, Beards[v[BEARD]]);
    }
    if (v[MOUSTACHE] > 1) {
        piece(&parts[4], "face%d_%d", fit, Mustaches[v[MOUSTACHE]]);
    }
    doc = wardrobe_mesh(actor, &style, parts, size);
fail:
    for (int k = 0; k < 6; k++) {
        free(parts[k].data);
    }
    return doc;
}
void release(fw_game_t *g) {
    App *a = g->state;
    for (unsigned j = 0; j < a->avatars; j++) {
        Avatar *v = &a->avatar[j];
        if (v->model) {
            fw_renderer_release_rigged_model(g->renderer, v->model);
        }
        for (int k = 0; k < v->n; k++) {
            free(v->clips[k].binding.tracks);
            if (!j) {
                free(v->clips[k].clip.tracks);
            }
        }
        *v = (Avatar){0};
    }
    if (a->rigMemory) {
        fw_alloc_release(a->rigMemory);
    }
    a->rigMemory = NULL;
    a->avatars = 0;
}
bool avatar_load(fw_game_t *g, Avatar *v, const char *path, Profile *look, unsigned color) {
    App *a = g->state;
    if (!g->renderer && !a->rigMemory) {
        a->rigMemory = fw_alloc_create("headless rigs", 128u << 20, 0);
    }
    size_t n;
    if (!path && !v->faces.count) {
        SET(v->faces.id[0], "normal");
        v->faces.count = 1;
        const Item *item = current(a);
        if (g->renderer && item && a->screen != STUDIO) {
            for (int k = 0; k < item->faces.count; k++) {
                if (!strcmp(item->faces.id[k], "normal") || !face_available(item->faces.id[k])) {
                    continue;
                }
                SET(v->faces.id[v->faces.count], "%s", item->faces.id[k]);
                v->faces.count++;
            }
        }
    }
    void *bytes = path ? lc_read(path, &n) : assemble(v, look, color, &n);
    if (bytes) {
        if (g->renderer) {
            v->model = fw_renderer_decode_rigged_model(g->renderer, bytes, n, &v->rig);
            if (v->model) {
                v->motion = fw_model_motion(v->model);
            }
        } else {
            fw_alloc_t *scratch = fw_alloc_create("rig load", 256u << 20, 0);
            const char *err = fw_rig_decode(bytes, n, a->rigMemory, scratch, &v->rig);
            if (err) {
                fprintf(stderr, "rig: %s\n", err);
            } else {
                v->motion = fw_motion_create(v->rig, a->rigMemory);
            }
            fw_alloc_release(scratch);
        }
        free(bytes);
    }
    return v->motion != NULL;
}

bool prepare(fw_game_t *g, unsigned count) {
    App *a = g->state;
    Item *i = current(a);
    release(g);
    if (!count || count > LC_PLAYERS) {
        return false;
    }
    for (int k = 0; i && k < i->faces.count; k++) {
        if (i->faceRequired[k] && !face_available(i->faces.id[k])) {
#ifdef LC_RELEASE
            report(a, i, "Invalid required expression faces.%s", i->faces.id[k]);
            return false;
#endif
        }
    }
    for (unsigned lib = 0; i && lib < i->libraries; lib++) {
        PropLibrary *entry = i->props + lib;
        if (entry->data) {
            continue;
        }
        bool valid = false;
        if (g->renderer) {
            entry->data = fw_renderer_load_parts(g->renderer, entry->path);
            valid = entry->data != NULL;
        } else {
            size_t bytes;
            void *glb = lc_read(entry->path, &bytes);
            fw_alloc_t *scratch = fw_alloc_create("props", 128u << 20, 0);
            const fw_part_colliders_t *parts = NULL;
            unsigned n = 0;
            valid = glb && !fw_part_decode_colliders(glb, bytes, scratch, &parts, &n) && n > 0;
            fw_alloc_release(scratch);
            free(glb);
        }
        if (!valid && !entry->optional) {
            report(a, i, "Cannot load props %.130s", entry->path);
            return false;
        }
    }
    for (unsigned j = 0; j < count; j++) {
        Avatar *v = &a->avatar[j];
        a->avatars++;
        Profile bot = a->profile;
        if (j) {
            bot.value[OUTFIT] = 0;
            bot.value[HAIR] = j * 7 % 32 + 1;
            bot.value[HAT] = bot.value[BEARD] = bot.value[MOUSTACHE] = 0;
            bot.value[SKIN] = j % 8;
            bot.value[FABRIC2] = (j + 2) % 8;
        }
        if (!avatar_load(g, v, NULL, j ? &bot : &a->profile, a->colors[j])) {
            report(a, i, "Cannot load assets/characters/humanoid.glb %.100s", SDL_GetError());
            release(g);
            return false;
        }
        for (int k = 0; k < (i ? i->clip_count : 1); k++) {
            const char *id = i ? i->clips[k] : "animations.idle";
            const char *name = strchr(id, '.') + 1;
            Bound *bound = &v->clips[v->n++];
            Clip *c = &a->avatar[0].clips[k].clip;
            if (i && i->invalid[k]) {
                continue;
            }
            if (!j) {
                char path[640];
                SET(path, "%s/assets/animations/%s.clip", i && id[0] == 'l' ? i->dir : ".", name);
                bool valid = clip_load(c, i ? i->id : "wardrobe", name, path);
                if (valid && i && i->dynamic && !i->checked) {
                    char why[180];
                    if (!clip_validate(c, v->rig, why, sizeof why)) {
                        valid = false;
                        fprintf(stderr, "%s / %s / humanoid: %s\n", i->id, name, why);
                        free(c->tracks);
                        c->tracks = NULL;
                        c->warned = true;
                    }
                }
                if (!valid) {
                    if (i) {
                        i->invalid[k] = true;
                    }
#ifdef LC_RELEASE
                    if (!i || !i->optional[k]) {
                        report(a, i, "Incompatible animation %s for humanoid", name);
                        release(g);
                        return false;
                    }
#endif
                    continue;
                }
            }
            if (!clip_bind(&bound->binding, c, v->rig, v->motion) && !j) {
#ifdef LC_RELEASE
                if (!i || !i->optional[k]) {
                    report(a, i, "Cannot bind animation %s to humanoid", name);
                    release(g);
                    return false;
                }
#endif
            }
        }
    }
    if (i) {
        i->checked = true;
    }
    return true;
}
static fw_vec3_t vec(LcVec v) { return fw_vec3(v.x, v.y, v.z); }
void scene(const fw_scene_context_t *ctx, fw_scene_draw_t *out) {
    const App *a = ctx->state;
    const LcScene *s = &a->scene;
    fw_alloc_t *f = ctx->frame;
    fw_environment_t *env = fw_alloc_push_struct(f, fw_environment_t);
    *env = fw_scene_daylight();
    if (a->screen == CLOSET || s->night) {
        env->night = true;
        env->ambient = fw_vec3(.49, .47, .6);
    }
    if (!env->night) {
        env->atmosphere_tint = fw_vec3(.58f, .85f, 1.62f);
    }
    if (a->screen == STUDIO) {
        env->ambient = fw_vec3(.65f, .68f, .77f);
        env->fog_start = 4.7f;
        env->fog_end = 15;
        env->fog_color = fw_vec3(.031f, .05f, .078f);
        env->fog_strength = 1;
    }
    out->environment = env;
    if (s->boxes) {
        fw_instance_t *boxes = fw_alloc_push_struct_array(f, fw_instance_t, s->boxes);
        for (unsigned i = 0; i < s->boxes; i++) {
            const LcBox *b = s->box + i;
            unsigned c = b->color;
            boxes[i] = (fw_instance_t){
                .center = vec(b->at),
                .size = vec(b->size),
                .yaw = b->yaw,
                .tilt = b->tilt,
                .tint = fw_vec3((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f)};
        }
        fw_rigid_batch_t *batch = fw_scene_rigid_batches(out, f, 1);
        *batch = fw_rigid_boxes(boxes, s->boxes);
    }
    if (a->screen == STUDIO) {
        studio_scene(a, out, f);
        return;
    }
    if (a->current >= 0 && a->current < a->total && a->items[a->current].libraries && s->props) {
        const Item *i = a->items + a->current;
        fw_part_batch_t *parts = fw_alloc_push_struct_array(f, fw_part_batch_t, 128);
        out->parts.batches = parts;
        for (unsigned k = 0; k < s->props && k < 128; k++) {
            const LcProp *p = s->prop + k;
            const fw_part_t *part = NULL;
            for (unsigned j = 0; j < i->libraries && !part; j++) {
                if (i->props[j].data) {
                    part = fw_part_find(i->props[j].data, p->name);
                }
            }
            if (!part) {
                continue;
            }
            unsigned c = p->color;
            fw_part_pose_t *pose = fw_alloc_push_struct(f, fw_part_pose_t);
            *pose = fw_box_pose((fw_instance_t){
                .center = vec(p->at), .size = {p->scale, p->scale, p->scale}, .yaw = p->yaw});
            parts[out->parts.count++] = (fw_part_batch_t){
                .part = part,
                .poses = pose,
                .count = 1,
                .tint = fw_vec3((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f)};
        }
    }
    fw_model_batch_t *batches = fw_alloc_push_struct_array(f, fw_model_batch_t, AVATAR_BATCHES);
    out->models = batches;
    for (unsigned i = 0; i < a->avatars; i++) {
        const LcActor *actor = &s->actor[i];
        if (!actor->scale) {
            continue;
        }
        const Avatar *v = &a->avatar[i];
        for (int k = 0; k < v->n; k++) {
            const Binding *b = &v->clips[k].binding;
            if (!b->clip || strcmp(b->clip->name, actor->clip)) {
                continue;
            }
            fw_model_instance_t inst = {
                .position = vec(actor->at), .scale = actor->scale, .yaw = actor->yaw};
            draw_avatar(v, out, f, inst, clip_sample(b, actor->time, inst, f), s->face[i]);
            break;
        }
    }
}

void draw_avatar(const Avatar *v, fw_scene_draw_t *out, fw_alloc_t *f, fw_model_instance_t instance,
                 const fw_skin_pose_t *pose, const char *expression) {
    if (!pose) {
        return;
    }
    fw_model_instance_t *inst = fw_alloc_push_struct(f, fw_model_instance_t);
    *inst = instance;
    const fw_skin_pose_t **skin = fw_alloc_push_struct(f, const fw_skin_pose_t *);
    *skin = pose;
    fw_model_batch_t *batches = (fw_model_batch_t *)out->models;
    int face = 0, piece = 0;
    if (expression && *expression) {
        for (int k = 1; k < v->faces.count; k++) {
            if (!strncmp(v->faces.id[k], expression, 32)) {
                face = k;
                break;
            }
        }
    }
    for (fw_animated_model_t *m = v->model; m && out->model_batch_count < AVATAR_BATCHES;
         m = fw_model_next_piece(m), ++piece) {
        if (v->bodyPieces && piece >= v->bodyPieces && piece != v->bodyPieces + face) {
            continue;
        }
        batches[out->model_batch_count++] =
            (fw_model_batch_t){.model = m, .instances = inst, .count = 1, .solved = skin};
    }
}
