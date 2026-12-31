#include "wardrobe_mesh.h"
#include "wardrobe_part.h"
#include "studio.h"
#include "catalog_names.h"
// Each fitted appearance uses the exported skeleton and inverse bind matrices.
// Expression changes only select a new material overlay.
const int limits[FIELDS] = {
    2, 6, 33, ARRAY(Beards), ARRAY(Mustaches), 5, 8, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 13, 5, 16};
void option_label(int f, int v, char val[64]) {
    if (f < 0 || f >= FIELDS || v < 0 || v >= limits[f]) {
        *val = 0;
        return;
    }
    if (f == BODY) {
        snprintf(val, 64, "%s", v ? "Female" : "Male");
    } else if (f == OUTFIT) {
        snprintf(val, 64, "%s", styles[v]);
    } else if (f == BEARD || f == MOUSTACHE) {
        snprintf(val, 64, "%s", facial_names[f == BEARD ? Beards[v] : Mustaches[v]]);
    } else if (f == LOGO) {
        snprintf(val, 64, "%s", logo_names[v]);
    } else if (f == HAT) {
        snprintf(val, 64, "%s",
                 ((const char *[]){"Outfit default", "Knight helm", "Cap", "Arena helmet", "None"})[v]);
    } else if (!v && f == HAIR) {
        snprintf(val, 64, "None");
    } else if (f == LOGO_SIZE) {
        snprintf(val, 64, "%d%%", 50 + 25 * v);
    } else {
        snprintf(val, 64, "%02d", v + ((f >= SKIN && f <= MISC) || f == LOGO_COLOR));
    }
}
const unsigned palette[] = {0x44ded0, 0xffcb5c, 0xf37593, 0x9675ff, 0x549aff, 0xff7752, 0x94dc69, 0xf0ebdf,
                            0x313752, 0x893e33, 0x45608a, 0xe29437, 0x38263f, 0x623c30, 0x202236, 0x8096aa};
const char *styles[] = {
    "Casual", "Knight of the Decagon", "Clue", "High Noon Sharpshooter", "High Noon Bandit", "Space Suit"};
const unsigned skin[] = {0xf6d1b4, 0xe9a375, 0xd78761, 0xb36e4b, 0x96543e, 0x743e2c, 0x593325, 0x3e241d};
static bool piece(Part *p, const char *format, int first, int second) {
    char name[80], path[128];
    snprintf(name, sizeof name, format, first, second);
    SET(path, "assets/characters/%s.part", name);
    size_t n;
    p->data = lc_read(path, &n);
    if (wardrobe_part_valid(p->data, n)) {
        p->n = wardrobe_u32(p->data);
        p->t = wardrobe_u32(p->data + 4);
        return true;
    }
    fprintf(stderr, "wardrobe: unavailable %s\n", path);
    free(p->data);
    *p = (Part){0};
    return false;
}
static unsigned char *assemble(Avatar *actor, const Appearance *profile, uint32_t color, size_t *size) {
    const int *v = profile->value;
    int fit = v[BODY];
    FaceStyle style = {.colors = {skin[v[SKIN]], color, palette[v[FABRIC2]], palette[v[FABRIC1]],
                                  palette[v[LEATHER1]], palette[v[METAL1]], 0xeae8ef, palette[v[METAL1]],
                                  palette[v[EYES]], palette[v[METAL2]], palette[v[LEATHER2]],
                                  palette[v[MISC]], palette[v[FABRIC2]], 0xfeffff, palette[v[MISC]],
                                  palette[v[HAIR_COLOR]]}};
    unsigned char *doc = NULL;
    Part parts[6] = {0};
    bool equipped = piece(&parts[0], "body%d_%d", v[OUTFIT], fit);
    if (!equipped && !piece(&parts[0], "body%d_%d", 0, fit)) {
        goto fail;
    }
    if (!piece(&parts[1], "head%d", fit, 0)) {
        goto fail;
    }
    if (equipped && v[OUTFIT] == 7) {
        // Use the original fitted hands and fingers beneath the armour.
        if (piece(&parts[5], "body0_%d", fit, 0)) {
            // The shared hands remain articulated inside the gloves.
            float underlay = 9.5f / 16;
            for (unsigned j = 0; j < parts[5].n; ++j) {
                memcpy(parts[5].data + 8 + 52 * j + 24, &underlay, sizeof underlay);
            }
        }
        style.colors[5] = 0x2b3246;
        style.colors[7] = 0x505874;
        style.colors[9] = 0x151b2b;
        style.colors[4] = 0x343c49;
        style.colors[2] = style.colors[3] = 0x191e29;
    }
    if (v[HAT] == 1) {
        piece(&parts[2], "body6_0", 0, 0);
    } else if (v[HAT] == 3) {
        if (v[OUTFIT] != 7 || !piece(&parts[2], "ion_guard", 0, 0)) {
            piece(&parts[2], "helmet", 0, 0);
        }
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
// The active avatar borrows a fit. Clips, expression sheets and poses remain
// scoped to the active game. Studio and headless rigs have their own lifetimes.
void clear_fits(fw_game_t *g) {
    App *a = g->state;
    for (int j = 0; j < LC_PLAYERS; j++) {
        struct Fit *fit = &a->fits[j];
        if (fit->model && fit->model != a->avatar[j].model) {
            fw_renderer_release_rigged_model(g->renderer, fit->model);
        }
        *fit = (struct Fit){0};
    }
}
void release(fw_game_t *g) {
    App *a = g->state;
    falls_clear(a);
    for (unsigned j = 0; j < a->avatars; j++) {
        Avatar *v = &a->avatar[j];
        if (v->model && v->model != a->fits[j].model) {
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
static const char *const regionJoint[LC_REGION_COUNT] = {"LeftUpperArm", "RightUpperArm", "LeftUpperLeg",
                                                         "RightUpperLeg", "Head"};
int avatar_region_root(const Avatar *v, unsigned region) {
    return region < LC_REGION_COUNT ? fw_rig_joint(v->rig, regionJoint[region]) : -1;
}

int avatar_region(const fw_rig_t *rig, int joint) {
    for (; joint >= 0; joint = fw_rig_parent(rig, joint)) {
        const char *name = fw_rig_joint_name(rig, joint);
        for (unsigned j = 0; j < LC_REGION_COUNT; j++) {
            if (!strcmp(name, regionJoint[j])) {
                return (int)j;
            }
        }
    }
    return -1;
}

// Compute each bind-space projector once per equipped rig, off the render path.
static void prepare_wounds(App *a, Avatar *v) {
    const Item *game = current(a);
    if (!a->blood || (!a->studio && (!game || !game->blood))) {
        return;
    }
    for (unsigned j = 0; j < LC_REGION_COUNT; j++) {
        bool arm = j <= LC_RIGHT_ARM, head = j == LC_HEAD;
        float side = (j == LC_LEFT_ARM || j == LC_LEFT_LEG) ? -1 : 1;
        fw_overlay_projector_t box = {
            .center = {head ? 0 : side * (arm ? .067f : .03f), head ? -.038f : -.025f, 0},
            .right = {1, 0, 0},
            .up = {0, 1, 0},
            .width = arm ? .45f : .37f,
            .height = head ? .31f : .48f,
            .depth = .46f,
            .rotation = side * .68f};
        fw_overlay_t cut = {.atlas = a->blood, .sprite = 4, .opacity = 1, .tint = {1, 1, 1}};
        if (fw_overlay_project(&cut.projection, box, v->rig, regionJoint[j])) {
            v->wound[j] = cut;
        }
    }
}

bool avatar_load(fw_game_t *g, Avatar *v, const char *path, const Appearance *look, unsigned color) {
    App *a = g->state;
    v->fit = look->value[BODY];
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
    bool interactive = a->studio || (current(a) && current(a)->skinHits);
    struct Fit *fit = g->renderer && !path && !interactive ? &a->fits[v - a->avatar] : NULL;
    if (fit && fit->model && fit->color == color && !memcmp(&fit->look, look, sizeof *look)) {
        v->model = fit->model;
        v->rig = fit->rig;
        v->motion = fit->motion;
        v->bodyPieces = fit->bodyPieces;
        wardrobe_sheets(g, v, look);
        prepare_wounds(a, v);
        return true;
    }
    bool base = path && !strcmp(path, HUMANOID_GLB);
    void *owned = base ? NULL : path ? lc_read(path, &n) : assemble(v, look, color, &n);
    const void *bytes = base ? humanoid_template(&n) : owned;
    if (bytes) {
        if (g->renderer) {
            v->model = interactive
                           ? fw_renderer_decode_pickable_rigged_model(g->renderer, bytes, n, &v->rig)
                           : fw_renderer_decode_rigged_model(g->renderer, bytes, n, &v->rig);
            if (v->model) {
                v->motion = fw_model_motion(v->model);
                if (fit && v->motion) {
                    if (fit->model) {
                        fw_renderer_release_rigged_model(g->renderer, fit->model);
                    }
                    *fit = (struct Fit){.model = v->model,
                                        .rig = v->rig,
                                        .motion = v->motion,
                                        .bodyPieces = v->bodyPieces,
                                        .color = color};
                    fit->look = *look;
                }
                if (!path) {
                    wardrobe_sheets(g, v, look);
                }
                prepare_wounds(a, v);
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
        free(owned);
    }
    return v->motion != NULL;
}

const char *avatar_variant(int fit, const char *name) {
    return fit == FIT_FEMALE && !strcmp(name, "walk") ? "walk_f" : NULL;
}

const Binding *avatar_binding(const Avatar *v, const char *name) {
    for (int k = 0; k < v->n; ++k) {
        const Bound *b = &v->clips[k];
        if (b->playback && !strcmp(b->binding.clip->name, name)) {
            return b->playback;
        }
    }
    return NULL;
}

bool prepare(fw_game_t *g, unsigned count) {
    App *a = g->state;
    Item *i = current(a);
    release(g);
    if (!count || count > LC_PLAYERS) {
        return false;
    }
    // Visual capacity is independent of the match roster. Undrawn slots have
    // scale zero and do not participate in rules, labels, input or voting.
    unsigned participants = count;
    if (i && i->game && i->game->actor_capacity > count) {
        count = i->game->actor_capacity;
    }
    if (count > LC_PLAYERS) {
        return false;
    }
    for (unsigned j = participants; j < count; ++j) {
        a->colors[j] = palette[(a->profile.value[PLAYER_COLOR] + j) % ARRAY(palette)];
    }
    for (int k = 0; i && k < i->faces.count; k++) {
        if (i->faceRequired[k] && !face_available(i->faces.id[k])) {
#ifdef LC_RELEASE
            report(a, i, "Invalid required expression faces.%s", i->faces.id[k]);
            return false;
#endif
        }
    }
    bool found[MAX_REQUIRED_PARTS] = {0};
    for (unsigned lib = 0; i && lib < i->libraries; lib++) {
        PropLibrary *entry = i->props + lib;
        uint64_t started = a->scripted && getenv("LC_REVIEW_PROFILE") ? SDL_GetTicksNS() : 0;
        bool valid = false;
        if (g->renderer) {
            if (!entry->data && (i->blood || i->impacts)) {
                entry->data = fw_renderer_load_pickable_parts(g->renderer, entry->path);
            }
            if (!entry->data) {
                entry->data = fw_renderer_load_parts(g->renderer, entry->path);
            }
            valid = entry->data != NULL;
            for (unsigned p = 0; valid && p < i->partCount; p++) {
                found[p] |= fw_part_find(entry->data, i->parts[p]) != NULL;
            }
        } else {
            size_t bytes;
            void *glb = lc_read(entry->path, &bytes);
            fw_alloc_t *scratch = fw_alloc_create("props", 128u << 20, 0);
            const fw_part_colliders_t *parts = NULL;
            unsigned n = 0;
            valid = glb && !fw_part_decode_colliders(glb, bytes, scratch, &parts, &n) && n > 0;
            for (unsigned p = 0; valid && p < i->partCount; p++) {
                for (unsigned k = 0; k < n; k++) {
                    found[p] |= !strcmp(parts[k].name, i->parts[p]);
                }
            }
            fw_alloc_release(scratch);
            free(glb);
        }
        if (started) {
            printf("library %s %.3f\n", entry->path, (SDL_GetTicksNS() - started) * 1e-6);
        }
        if (!valid && !entry->optional) {
            report(a, i, "Cannot load props %.130s", entry->path);
            return false;
        }
    }
    for (unsigned p = 0; i && p < i->partCount; p++) {
        if (found[p]) {
            continue;
        }
#ifdef LC_RELEASE
        report(a, i, "Missing required prop part %s", i->parts[p]);
        return false;
#else
        fprintf(stderr, "%s: missing required prop part %s\n", i->id, i->parts[p]);
#endif
    }
    // Token and vehicle-only games still validate all props, but need no fitted skinned meshes.
    if (i && !i->humanoid && !i->clip_count && !i->skinHits && !i->faces.count) {
        i->checked = true;
        return true;
    }
    for (unsigned j = 0; j < count; j++) {
        Avatar *v = &a->avatar[j];
        a->avatars++;
        Appearance bot = a->profile.look;
        if (a->online) {
            /* Until appearance invitations are added, every peer builds the
             * same small deterministic wardrobe from its installed assets. */
            bot = (Appearance){0};
            bot.value[BODY] = j % 2;
            bot.value[PLAYER_COLOR] = j % 16;
        }
        if (j) {
            bot.value[OUTFIT] = 0;
            bot.value[HAIR] = j * 7 % 32 + 1;
            bot.value[HAT] = bot.value[BEARD] = bot.value[MOUSTACHE] = 0;
            bot.value[SKIN] = j % 8;
            bot.value[FABRIC2] = (j + 2) % 8;
        }
        if (i && i->ion) {
            bot.value[OUTFIT] = 7;
            bot.value[HAT] = 3;
        }
        if (!avatar_load(g, v, NULL, &bot, a->colors[j])) {
            report(a, i, "Cannot load assets/characters/humanoid.glb %.100s", SDL_GetError());
            release(g);
            return false;
        }
        for (int k = 0; k < (i ? i->clip_count : 1); k++) {
            const Asset ref = i ? i->clips[k] : resolve_asset("animations.idle", ".", NULL, true);
            const char *name = ref.name;
            Bound *bound = &v->clips[v->n++];
            Clip *c = &a->avatar[0].clips[k].clip;
            if (i && i->invalid[k]) {
                continue;
            }
            if (!j) {
                char path[640];
                asset_path(path, sizeof path, &ref, i ? i->dir : ".");
                const char *loose = NULL;
#ifndef LC_RELEASE
                loose = path;
#endif
                bool valid = ref.local ? clip_load(c, i->id, name, path) : humanoid_load_clip(c, name, loose);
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
                    if (ref.required) {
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
                if (ref.required) {
                    report(a, i, "Cannot bind animation %s to humanoid", name);
                    release(g);
                    return false;
                }
#endif
            }
        }
        // Choose after binding so declaration order is irrelevant and a missing
        // or incompatible variant leaves the original shared animation intact.
        for (int k = 0; k < (i ? i->declaredClips : v->n); ++k) {
            Bound *b = &v->clips[k];
            if (!b->binding.clip) {
                continue;
            }
            const char *variant = i && !i->clips[k].local ? avatar_variant(v->fit, i->clips[k].name) : NULL;
            int alt = variant ? shared_clip(i, variant) : -1;
            b->playback = alt >= 0 && v->clips[alt].binding.clip ? &v->clips[alt].binding : &b->binding;
        }
    }
    if (i) {
        i->checked = true;
    }
    return true;
}
static fw_vec3_t vec(LcVec v) { return fw_vec3(v.x, v.y, v.z); }
static void missing_query(const App *a, const char *kind, const char *id) {
    if (a->current < 0 || a->current > STUDIO_SLOT || !*id) {
        return;
    }
    // Presentation is single-threaded. Bound diagnostic storage even for generated names.
    static char seen[512][100];
    static unsigned count;
    char key[100];
    SET(key, "%s / %s / %.31s", a->items[a->current].id, kind, id);
    for (unsigned i = 0; i < count; i++) {
        if (!strcmp(seen[i], key)) {
            return;
        }
    }
    if (count < ARRAY(seen)) {
        SET(seen[count], "%s", key);
        count++;
        fprintf(stderr, "%s: undeclared or unavailable\n", key);
    }
}
// Group by resolved handle and finish. Keep logo overlays separate.
static void submit_props(const App *a, fw_scene_draw_t *out, fw_alloc_t *f,
                         const fw_pose_t *const *actors) {
    const Item *game = &a->items[a->current];
    const LcScene *s = &a->scene;
    unsigned count = s->props < ARRAY(s->prop) ? s->props : ARRAY(s->prop);
    const LcGame *g = game->game;
    unsigned sets = s->scenery && g && g->size == sizeof *g && g->scenery && g->sceneryCount <= 64
                        ? g->sceneryCount
                        : 0;
    fw_part_batch_t *parts = fw_alloc_push_struct_array(f, fw_part_batch_t, count + sets);
    unsigned copies = s->copies <= ARRAY(s->copy) ? s->copies : 0;
    fw_part_pose_t *poses = fw_alloc_push_struct_array(f, fw_part_pose_t, count + copies);
    fw_part_pose_t transforms[ARRAY(s->prop)];
    unsigned group[ARRAY(s->prop)], color[ARRAY(s->prop)], start[ARRAY(s->prop)];
    // Frame-local lookups cannot outlive a game switch, refresh, or replay cut.
    const char *names[ARRAY(s->prop)];
    const fw_part_t *resolved[ARRAY(s->prop)];
    unsigned used = 0;
    out->parts.batches = parts;
    for (unsigned k = 0; k < count; k++) {
        const LcProp *p = s->prop + k;
        group[k] = count;
        float height = s->propHeight[k] > 0 ? s->propHeight[k] : p->scale;
        fw_part_pose_t *pose = &transforms[k];
        *pose = fw_box_pose((fw_instance_t){.center = vec(p->at),
                                            .size = {p->scale, height, p->scale},
                                            .yaw = p->yaw,
                                            .tilt = s->propTilt[k]});
        const float *q = s->propRotation[k];
        if (q[0] || q[1] || q[2] || q[3]) {
            fw_part_pose_t basis = *pose;
            basis.origin = fw_vec3(0, 0, 0);
            pose->x = fw_part_point(basis, fw_quat_rotate(q, fw_vec3(1, 0, 0)));
            pose->y = fw_part_point(basis, fw_quat_rotate(q, fw_vec3(0, 1, 0)));
            pose->z = fw_part_point(basis, fw_quat_rotate(q, fw_vec3(0, 0, 1)));
        }
        const LcAttachment *m = &s->mount[k];
        if (m->seat) {
            unsigned i = m->seat - 1;
            if (i >= LC_PLAYERS || !actors[i] || !memchr(m->joint, 0, sizeof m->joint)) {
                continue;
            }
            const fw_rig_t *rig = a->avatar[i].rig;
            int joint = fw_rig_joint(rig, m->joint);
            if (joint < 0) {
                missing_query(a, "attachment joint", m->joint);
                continue;
            }
            int region = avatar_region(rig, joint);
            if ((region >= 0 && region < LC_REGION_COUNT && (s->hidden[i] & (1u << region))) ||
                !fw_pose_attachment(actors[i], joint, *pose, pose)) {
                continue;
            }
        }
        if (!memchr(p->name, 0, sizeof p->name)) {
            continue;
        }
        unsigned n = 0;
        while (n < used && strcmp(names[n], p->name)) {
            n++;
        }
        if (n == used) {
            names[n] = p->name;
            resolved[n] = NULL;
            for (unsigned j = 0; j < game->libraries && !resolved[n]; j++) {
                if (game->props[j].data) {
                    resolved[n] = fw_part_find(game->props[j].data, p->name);
                }
            }
            used++;
        }
        const fw_part_t *part = resolved[n];
        if (!part) {
            missing_query(a, "prop", p->name);
            continue;
        }
        fw_overlays_t layers = wardrobe_prop_logo(a, f, s, k);
        if (game->warning && s->groundProp == k + 1 && s->warning.radius > 0) {
            layers = ground_warning(a, f, s, pose, layers);
        }
        unsigned finish = (p->color & 0xffffffu) | ((unsigned)s->propGain[k] << 24);
        unsigned batch = out->parts.count;
        bool ground = (game->blood || game->impacts) && s->groundProp == k + 1 && !out->layer_count;
        bool sky = s->skyProp == k + 1;
        if (!layers.count && !ground && !sky) {
            for (unsigned j = 0; j < batch; j++) {
                if (parts[j].part == part && color[j] == finish && !parts[j].overlays.count &&
                    parts[j].geometry.mobility != FW_GEOMETRY_STATIC && !parts[j].geometry.disable) {
                    batch = j;
                    break;
                }
            }
        }
        if (batch == out->parts.count) {
            parts[batch] =
                (fw_part_batch_t){.part = part, .overlays = layers, .tint = world_color(p->color)};
            if (ground) {
                parts[batch].geometry = fw_geometry_static();
            }
            if (sky) {
                parts[batch].geometry.disable = FW_GEOMETRY_CAST_SHADOW | FW_GEOMETRY_CAPTURE |
                                                FW_GEOMETRY_PICK | FW_GEOMETRY_DECALS;
            }
            color[batch] = finish;
            if (s->propGain[k]) {
                parts[batch].tint = fw_scale(parts[batch].tint, s->propGain[k] / 16.f);
            }
            out->parts.count++;
        }
        group[k] = batch;
        parts[batch].count++;
    }
    for (unsigned j = 0; j < copies; j++) {
        unsigned k = s->copy[j].source;
        if (k < count && group[k] != count && !s->mount[k].seat) {
            parts[group[k]].count++;
        }
    }
    unsigned first = 0;
    for (unsigned j = 0; j < out->parts.count; j++) {
        start[j] = first;
        parts[j].poses = poses + first;
        first += parts[j].count;
    }
    for (unsigned k = 0; k < count; k++) {
        if (group[k] == count) {
            continue;
        }
        fw_part_pose_t *pose = &poses[start[group[k]]++];
        *pose = transforms[k];
        for (unsigned j = 0; j < 4; j++) {
            pose->weights[j] = lc_clamp(s->propWeights[k][j], 0, 1);
        }
    }
    for (unsigned j = 0; j < copies; j++) {
        unsigned k = s->copy[j].source;
        if (k >= count || group[k] == count || s->mount[k].seat) {
            continue;
        }
        const LcProp *p = &s->prop[k];
        fw_part_pose_t *pose = &poses[start[group[k]]++];
        *pose = fw_box_pose((fw_instance_t){
            .center = vec(s->copy[j].at),
            .size = {p->scale, s->propHeight[k] > 0 ? s->propHeight[k] : p->scale, p->scale},
            .yaw = s->copy[j].yaw,
            .tilt = s->copy[j].pitch});
    }
    unsigned remaining = 4096;
    for (unsigned j = 0; j < sets; j++) {
        const LcScenery *set = g->scenery + j;
        if (!set->count || set->count > remaining || !set->placements || !set->part) {
            continue;
        }
        const fw_part_t *part = NULL;
        for (unsigned k = 0; k < game->libraries && !part; k++) {
            if (game->props[k].data) {
                part = fw_part_find(game->props[k].data, set->part);
            }
        }
        if (!part) {
            missing_query(a, "scenery", set->part);
            continue;
        }
        remaining -= set->count;
        fw_part_pose_t *instances = fw_alloc_push_struct_array(f, fw_part_pose_t, set->count);
        unsigned n = 0;
        for (unsigned k = 0; k < set->count; k++) {
            const LcPlacement *p = set->placements + k;
            float d = p->scale;
            if (d > 0 && isfinite(d + p->yaw + p->at.x + p->at.y + p->at.z)) {
                instances[n++] =
                    fw_box_pose((fw_instance_t){.center = vec(p->at), .size = {d, d, d}, .yaw = p->yaw});
            }
        }
        if (n) {
            parts[out->parts.count++] = (fw_part_batch_t){
                .part = part, .poses = instances, .count = n, .tint = world_color(set->color)};
        }
    }
}
// Layer the same cut across both sides of a separation. Projecting on the
// bind mesh keeps the color on the skin as the parent falls and the part spins.
static void wounds(const App *a, const Avatar *v, fw_scene_draw_t *out, fw_alloc_t *f, unsigned first,
                   unsigned regions) {
    if (!regions || !a->scene.bloodyCuts || !a->blood) {
        return;
    }
    fw_overlay_t cuts[LC_REGION_COUNT];
    unsigned n = 0;
    for (unsigned j = 0; j < LC_REGION_COUNT; j++) {
        if ((regions & (1u << j)) && v->wound[j].atlas) {
            cuts[n++] = v->wound[j];
        }
    }
    if (!n) {
        return;
    }
    fw_model_batch_t *batches = (fw_model_batch_t *)out->models;
    for (unsigned k = first; k < out->model_batch_count; k++) {
        fw_overlays_t *stack = &batches[k].overlays;
        unsigned room = FW_MAX_OVERLAYS - stack->count;
        if (!room) {
            continue;
        }
        unsigned extra = n < room ? n : room;
        fw_overlay_t *layers = fw_alloc_push_struct_array(f, fw_overlay_t, stack->count + extra);
        if (stack->count) {
            memcpy(layers, stack->layers, sizeof(*layers) * stack->count);
        }
        memcpy(layers + stack->count, cuts, sizeof(*layers) * extra);
        *stack = (fw_overlays_t){layers, stack->count + extra};
    }
}

static fw_part_pose_t pitch_basis(float pitch) {
    return fw_box_pose((fw_instance_t){.size = {1, 1, 1}, .tilt = pitch});
}

fw_pose_t *avatar_pose(const Binding *b, float time, fw_model_instance_t inst, float tilt,
                       fw_alloc_t *scratch) {
    fw_pose_t *p = clip_pose(b, time, true, inst, scratch);
    return p && (!tilt || fw_pose_transform(p, pitch_basis(tilt))) ? p : NULL;
}

static const fw_skin_pose_t *actor_pose(const App *a, unsigned i, const Binding *b, float time,
                                        fw_model_instance_t *inst, fw_alloc_t *scratch,
                                        const fw_pose_t **solved) {
    fw_pose_t *p = fall_pose(a, i, inst, scratch);
    unsigned hide = a->scene.hidden[i];
    if (!p) {
        float tilt = a->scene.actorPitch[i];
        float weight = a->scene.blend[i].weight;
        if (!hide && !tilt && !solved && !(weight > 0)) {
            return clip_sample(b, time, *inst, scratch);
        }
        bool upper = a->scene.upperBody & (1u << i);
        if (upper && weight > 0 && weight <= 1 && memchr(a->scene.blend[i].clip, 0, 32)) {
            const Binding *action = avatar_binding(a->avatar + i, a->scene.blend[i].clip);
            p = upper_pose(b, time, action, a->scene.blend[i].time, weight, *inst, scratch);
            if (!p) {
                missing_query(a, "upper body", a->scene.blend[i].clip);
            } else if (tilt && !fw_pose_transform(p, pitch_basis(tilt))) {
                p = NULL;
            }
        }
        if (!p) {
            p = avatar_pose(b, time, *inst, tilt, scratch);
        }
        if (!upper && p && weight > 0 && weight <= 1 && memchr(a->scene.blend[i].clip, 0, 32)) {
            const Binding *other = avatar_binding(a->avatar + i, a->scene.blend[i].clip);
            if (other) {
                fw_pose_t *target = avatar_pose(other, a->scene.blend[i].time, *inst, tilt, scratch);
                if (target) {
                    fw_ragdoll_recover(p, target, weight);
                }
            } else {
                missing_query(a, "blend clip", a->scene.blend[i].clip);
            }
        }
    }
    if (p && hide) {
        avatar_hide(p, a->avatar + i, hide);
    }
    if (solved) {
        *solved = p;
    }
    return p ? fw_pose_finish(p, scratch) : NULL;
}

// Project onto the same triangles and pose that produced the displayed frame.
bool avatar_pick(const Avatar *v, fw_pick_ray_t ray, int layer, fw_model_instance_t instance,
                 const fw_skin_pose_t *skin, fw_surface_hit_t *best) {
    bool closer = false;
    bool decal = layer >= 0;
    if (!skin || !v->model || (decal && !v->bodyPieces)) {
        return false;
    }
    int piece = 0;
    for (fw_animated_model_t *m = v->model; m; m = fw_model_next_piece(m), piece++) {
        if (decal && (piece > v->bodyPieces || ((piece == v->bodyPieces) != (layer == DECAL_FACE)))) {
            continue;
        }
        fw_surface_hit_t hit;
        if (fw_pick_skin_pose(fw_model_pick_skin(m), instance, skin, ray, &hit) &&
            (!best->distance || hit.distance < best->distance)) {
            *best = hit;
            closer = true;
        }
    }
    return closer;
}

static const fw_skin_pose_t *sample_actor(const App *a, unsigned i, fw_model_instance_t *inst,
                                         fw_alloc_t *scratch, const fw_pose_t **solved) {
    const LcActor *actor = &a->scene.actor[i];
    if (!actor->scale) {
        return NULL;
    }
    const Binding *b = avatar_binding(a->avatar + i, actor->clip);
    if (b) {
        *inst = (fw_model_instance_t){.position = vec(actor->at), .scale = actor->scale, .yaw = actor->yaw};
        return actor_pose(a, i, b, actor->time, inst, scratch, solved);
    }
    missing_query(a, "humanoid clip", actor->clip);
    return NULL;
}

const fw_skin_pose_t *avatar_actor_pose(const App *a, unsigned i, fw_model_instance_t *inst,
                                        fw_alloc_t *scratch) {
    return sample_actor(a, i, inst, scratch, NULL);
}

void avatar_hide(fw_pose_t *p, const Avatar *v, unsigned hide) {
    for (unsigned j = 0; j < LC_REGION_COUNT; j++) {
        if (hide & (1u << j)) {
            int root = avatar_region_root(v, j);
            if (root >= 0) {
                fw_pose_collapse(p, (unsigned)root, false);
            }
        }
    }
}

// Draw a separated branch from its original skin and dye palette. Reuse
// the actor's model, including fitted sleeves, footwear and gloves.
static void fragments(const App *a, fw_scene_draw_t *out, fw_alloc_t *f) {
    const LcScene *s = &a->scene;
    for (unsigned j = 0; j < s->fragments && j < LC_FRAGMENTS; j++) {
        const LcFragment *piece = s->fragment + j;
        if (piece->player >= a->avatars) {
            continue;
        }
        const Avatar *v = a->avatar + piece->player;
        int joint = avatar_region_root(v, piece->region);
        if (joint < 0) {
            continue;
        }
        fw_model_instance_t at = {.position = vec(piece->at), .scale = 1, .yaw = piece->yaw};
        if (a->studio) {
            if (j < LC_REGION_COUNT && a->studio->pieces[j].skin) {
                unsigned first = out->model_batch_count;
                draw_avatar(a, v, out, f, a->studio->pieces[j].instance, a->studio->pieces[j].skin, NULL,
                            &a->studio->draft, 0);
                wounds(a, v, out, f, first, 1u << piece->region);
            }
            continue;
        }
        fw_pose_t *p;
        if (a->fallFrame.limb[j].count) {
            p = fragment_pose(a, j, &at, f);
        } else {
            // Explicitly posed SDK fragments can still follow a custom trajectory.
            p = fw_pose_sample(v->rig, (fw_model_instance_t){.scale = 1}, f);
            fw_vec3_t pivot;
            if (!p || !fw_pose_point_world(p, joint, fw_vec3(0, 0, 0), &pivot)) {
                continue;
            }
            fw_part_pose_t basis = pitch_basis(piece->pitch);
            basis.origin = fw_scale(fw_part_point(basis, pivot), -1);
            if (!fw_pose_transform(p, basis)) {
                continue;
            }
        }
        if (!p || !fw_pose_collapse(p, joint, true)) {
            continue;
        }
        unsigned first = out->model_batch_count;
        draw_avatar(a, v, out, f, at, fw_pose_finish(p, f), NULL, &a->decals, 0);
        wounds(a, v, out, f, first, 1u << piece->region);
    }
}

static void draw_group(const App *a, const Avatar *v, fw_scene_draw_t *out, fw_alloc_t *f,
                       fw_model_instance_t *inst, const fw_skin_pose_t **skin, unsigned count,
                       const char *expression, const Decals *decals, int logo) {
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
    fw_overlays_t body = {0}, head = {0};
    if (v->bodyPieces) {
        head = wardrobe_face(v, f, face, decals->layer[DECAL_FACE]);
        body = wardrobe_logo(a, f, logo, decals->layer[DECAL_LOGO], 1);
    }
    for (fw_animated_model_t *m = v->model; m && out->model_batch_count < AVATAR_BATCHES;
         m = fw_model_next_piece(m), ++piece) {
        batches[out->model_batch_count++] =
            (fw_model_batch_t){.model = m,
                               .instances = inst,
                               .count = count,
                               .solved = skin,
                               .overlays = piece == v->bodyPieces ? head : body};
    }
}

// Group independent samples by wardrobe source. One model batch per piece
// regardless of crowd size. No allocator state or renderer handles enter replay.
static void extras(const App *a, fw_scene_draw_t *out, fw_alloc_t *f) {
    const LcScene *s = &a->scene;
    if (!s->extras || s->extras > ARRAY(s->extra)) {
        return;
    }
    fw_model_instance_t *instances = fw_alloc_push_struct_array(f, fw_model_instance_t, s->extras);
    const fw_skin_pose_t **skins = fw_alloc_push_struct_array(f, const fw_skin_pose_t *, s->extras);
    unsigned used = 0;
    for (unsigned j = 0; j < a->avatars; j++) {
        const Avatar *v = a->avatar + j;
        unsigned first = used;
        for (unsigned k = 0; k < s->extras; k++) {
            if (s->extra[k].source != j) {
                continue;
            }
            const LcActor *actor = &s->extra[k].actor;
            if (!(actor->scale > 0) || !memchr(actor->clip, 0, sizeof actor->clip)) {
                continue;
            }
            const Binding *b = avatar_binding(v, actor->clip);
            if (!b) {
                missing_query(a, "extra clip", actor->clip);
                continue;
            }
            instances[used] =
                (fw_model_instance_t){.position = vec(actor->at), .scale = actor->scale, .yaw = actor->yaw};
            skins[used] = clip_sample(b, actor->time, instances[used], f);
            if (skins[used]) {
                used++;
            }
        }
        if (used > first) {
            draw_group(a, v, out, f, instances + first, skins + first, used - first, NULL, &a->decals, 0);
        }
    }
}
void scene(const fw_scene_context_t *ctx, fw_scene_draw_t *out) {
    const App *a = ctx->state;
    const LcScene *s = &a->scene;
    draw_sand(ctx, out, s);
    fw_alloc_t *f = ctx->frame;
    fw_environment_t *env = fw_alloc_push_struct(f, fw_environment_t);
    *env = fw_scene_daylight();
    if (a->screen == HOME || a->screen == CLOSET || s->night) {
        env->night = true;
        env->ambient = fw_vec3(.49, .47, .6);
    }
    if (!env->night) {
        env->sun.cast_shadows = true;
        env->fog_start = 78;
        env->fog_end = 220;
        env->fog_strength = .28f;
        env->atmosphere_tint = fw_vec3(.58f, .85f, 1.62f);
    }
    if (a->screen == HOME || a->screen == STUDIO || a->screen == CLOSET) {
        // Broad strips leave moving highlights on curved metal as the view or model turns.
        static const fw_light_t panels[] = {
            {.type = FW_LIGHT_RECT,
             .position = {1.65f, 1.65f, 2.45f},
             .half_right = {-.34f, 0, .23f},
             .half_up = {0, 1.2f, 0},
             .color = {1, .94f, .84f},
             .intensity = 5.f,
             .radius = 7},
            {.type = FW_LIGHT_RECT,
             .position = {-2.2f, 1.55f, -.55f},
             .half_right = {.08f, 0, -.32f},
             .half_up = {0, 1.12f, 0},
             .color = {.76f, .85f, 1.f},
             .intensity = 4.f,
             .radius = 6},
        };
        out->lights = panels;
        out->light_count = ARRAY(panels);
        env->ambient = fw_vec3(.36f, .37f, .4f);
    }
    if (a->screen == STUDIO) {
        env->sun.cast_shadows = true;
        env->sun.direction = fw_vec3(.45f, -1.f, -.42f);
        env->sun.color = fw_vec3(.7f, .65f, .57f);
        fw_vec3_t delta = fw_sub(vec(s->eye), a->studio->focus);
        float distance = sqrtf(fw_dot(delta, delta));
        env->fog_start = distance + 1.4f;
        env->fog_end = env->fog_start + 5;
        env->fog_color = fw_vec3(.058f, .063f, .073f);
        env->fog_strength = 1;
    }
    if (a->screen == CLOSET) {
        env->sun.cast_shadows = true;
        env->fog_color = world_color(menu_color(a));
        env->fog_start = 4.6f * a->previewView.zoom;
        env->fog_end = env->fog_start + 3.2f;
        env->fog_strength = .94f;
    }
    if (s->blackStage) {
        // A zero fog end requests Fieldwork's default distance haze.
        env->fog_end = 256;
        env->fog_strength = 0;
        env->ambient = fw_vec3(.52f, .52f, .52f);
        env->sun.direction = fw_vec3(-.3f, -1.f, .35f);
        env->sun.cast_shadows = true;
    }
    if (lc_vlength(s->sunDirection) > .0001f) {
        env->ambient = vec(s->ambient);
        env->sun.direction = vec(lc_vunit(s->sunDirection));
        env->sun.color = vec(s->sunColor);
        env->sun.cast_shadows = true;
    }
    if (s->boardView) {
        if (s->boardLight > 0) {
            float level = fminf(4, s->boardLight);
            env->ambient = fw_vec3(level, level, level);
            env->sun.color = fw_vec3(0, 0, 0);
            env->skylight = FW_SKYLIGHT_OFF;
        }
        env->sun.cast_shadows = false;
        env->fog_strength = 0;
    }
    if (s->fogEnd > s->fogStart && s->fogStart >= 0) {
        env->fog_start = s->fogStart;
        env->fog_end = s->fogEnd;
        env->fog_color = vec(s->fogColor);
        env->fog_strength = s->fogStrength;
    }
    if (s->lights && a->screen != STUDIO) {
        unsigned n = s->lights < ARRAY(s->light) ? s->lights : ARRAY(s->light);
        fw_light_t *points = fw_alloc_push_struct_array(f, fw_light_t, n);
        for (unsigned i = 0; i < n; i++) {
            const LcPointLight *p = s->light + i;
            points[i] = (fw_light_t){.type = FW_LIGHT_POINT,
                                     .position = vec(p->at),
                                     .color = vec(p->color),
                                     .intensity = p->intensity,
                                     .radius = p->radius,
                                     .cast_shadows = p->shadow};
        }
        out->lights = points;
        out->light_count = n;
    }
    out->environment = env;
    draw_volumes(ctx, out, s);
    bool sandFloor = out->layer_count && s->groundProp && s->bloodyCuts && s->sandCover.thickness > 0;
    if (s->boxes || sandFloor) {
        unsigned first = s->radialFirst, count = s->radialLength, copies = s->radialCopies;
        if (first >= s->boxes || !count || count > s->boxes - first || copies < 2 || copies > 32 ||
            count * copies > LC_RADIAL_LIMIT) {
            copies = 1;
        }
        unsigned total = s->boxes + count * (copies - 1);
        fw_instance_t *boxes = fw_alloc_push_struct_array(f, fw_instance_t, total);
        for (unsigned i = 0; i < s->boxes; i++) {
            const LcBox *b = s->box + i;
            boxes[i] = (fw_instance_t){.center = vec(b->at),
                                       .size = vec(b->size),
                                       .yaw = b->yaw,
                                       .tilt = b->tilt,
                                       .tint = world_color(b->color)};
            if (s->radiance[i]) {
                boxes[i].tile = FW_SIGNAL;
                boxes[i].tint = fw_scale(boxes[i].tint, s->radiance[i] / 16.f);
            }
        }
        for (unsigned k = 1; k < copies; ++k) {
            float angle = 2 * LC_PI * k / copies, cs = cosf(angle), sn = sinf(angle);
            for (unsigned i = 0; i < count; ++i) {
                fw_instance_t b = boxes[first + i];
                float x = b.center.x, z = b.center.z;
                b.center.x = cs * x + sn * z;
                b.center.z = cs * z - sn * x;
                b.yaw += angle;
                boxes[s->boxes + (k - 1) * count + i] = b;
            }
        }
        // Only the stationary floor receives marks. The camera backdrop
        // and optional grid stay out of Fieldwork's decal receiver geometry.
        bool floor = (a->screen == STUDIO || s->floorMarks) && s->bloodyCuts;
        // Separate glowing geometry so a flame or beam cannot eclipse its own lights.
        unsigned solid = total;
        for (unsigned k = floor; k < solid;) {
            if (boxes[k].tile == FW_SIGNAL) {
                fw_instance_t swap = boxes[--solid];
                boxes[solid] = boxes[k];
                boxes[k] = swap;
            } else {
                k++;
            }
        }
        unsigned batches = sandFloor + floor + (solid > floor) + (solid < total);
        fw_rigid_batch_t *batch = fw_scene_rigid_batches(out, f, batches);
        if (sandFloor) {
            sand_receiver(batch, out->layers, f);
            batch++;
        }
        if (floor) {
            *batch = fw_rigid_boxes(boxes, 1);
            batch->geometry = fw_geometry_static();
            batch++;
        }
        if (solid > floor) {
            *batch = fw_rigid_boxes(boxes + floor, solid - floor);
            batch->geometry.disable = FW_GEOMETRY_DECALS;
            batch++;
        }
        if (solid < total) {
            *batch = fw_rigid_boxes(boxes + solid, total - solid);
            batch->geometry.disable = FW_GEOMETRY_CAST_SHADOW | FW_GEOMETRY_DECALS;
        }
    }
    if (a->screen == STUDIO) {
        studio_scene(a, out, f);
        wounds(a, a->avatar, out, f, 0, s->hidden[0]);
        fragments(a, out, f);
        return;
    }
    const fw_pose_t *actors[LC_PLAYERS] = {0};
    fw_model_batch_t *batches = fw_alloc_push_struct_array(f, fw_model_batch_t, AVATAR_BATCHES);
    out->models = batches;
    for (unsigned i = 0; i < a->avatars; i++) {
        if (s->hiddenActors & (1u << i)) {
            continue;
        }
        fw_model_instance_t inst;
        const fw_skin_pose_t *pose =
            sample_actor(a, i, &inst, f, s->mounted & (1u << i) ? &actors[i] : NULL);
        if (!pose) {
            continue;
        }
        const Avatar *v = &a->avatar[i];
        unsigned first = out->model_batch_count;
        draw_avatar(a, v, out, f, inst, pose, s->face[i], &a->decals,
                    i || s->logoSize ? 0 : a->profile.value[LOGO]);
        wounds(a, v, out, f, first, s->hidden[i]);
    }
    extras(a, out, f);
    if (a->current >= 0 && a->current <= STUDIO_SLOT && (s->props || s->scenery)) {
        uint64_t begin = a->measuring ? SDL_GetTicksNS() : 0;
        submit_props(a, out, f, actors);
        if (a->measuring) {
            printf("props %u %u %.3f\n", s->props, out->parts.count, (SDL_GetTicksNS() - begin) * .001);
        }
    }
    fragments(a, out, f);
}

void draw_avatar(const App *a, const Avatar *v, fw_scene_draw_t *out, fw_alloc_t *f,
                 fw_model_instance_t instance, const fw_skin_pose_t *pose, const char *expression,
                 const Decals *decals, int logo) {
    if (!pose) {
        return;
    }
    fw_model_instance_t *inst = fw_alloc_push_struct(f, fw_model_instance_t);
    *inst = instance;
    const fw_skin_pose_t **skin = fw_alloc_push_struct(f, const fw_skin_pose_t *);
    *skin = pose;
    draw_group(a, v, out, f, inst, skin, 1, expression, decals, logo);
}
