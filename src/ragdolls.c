#include "ragdolls.h"
#include "body_physics.h"

// Fit colliders to the actual skeleton in hierarchy order. Unsimulated
// helper joints and digits follow their nearest physical parent in Fieldwork.
static const char *bind_body(const fw_rig_t *rig, fw_alloc_t *memory, DollForm *form, unsigned missing,
                             int branch) {
    unsigned count = fw_rig_joint_count(rig);
    if (!count || count > JOINTS) {
        return "Unsupported rig size";
    }
    fw_ragdoll_part_t parts[FW_RAGDOLL_PARTS] = {0};
    int visited[JOINTS] = {0}, attached[JOINTS] = {0};
    unsigned used = 0;
    for (unsigned pass = 0; pass < count; pass++) {
        bool progress = false;
        for (unsigned k = 0; k < count; k++) {
            int parent = fw_rig_parent(rig, k);
            if (visited[k] || (parent >= 0 && !visited[parent])) {
                continue;
            }
            visited[k] = 1;
            progress = true;
            attached[k] = parent < 0 ? -1 : attached[parent];
            // The first physical bone can be a shoulder, hip or the head.
            // Omit the rest of the skeleton from a detached branch, or skip
            // every missing subtree when building the surviving body.
            int region = avatar_region(rig, k);
            if (branch >= 0 ? region != branch : region >= 0 && (missing & (1u << region))) {
                continue;
            }
            fw_ragdoll_part_t p;
            if (!body_physics_part(rig, k, &p)) {
                continue;
            }
            p.parent = attached[k] < 0 ? FW_RAGDOLL_NO_PARENT : (unsigned)attached[k];
            if (used == FW_RAGDOLL_PARTS) {
                return "Too many physical parts";
            }
            attached[k] = used;
            form->names[used] = p.bone;
            parts[used++] = p;
        }
        if (!progress) {
            break;
        }
    }
    if (!used || (branch < 0 && used < 2)) {
        return "This rig has no articulated body";
    }
    form->count = used;
    return fw_ragdoll_bind(rig, &(fw_ragdoll_desc_t){parts, used}, memory, &form->binding);
}

int doll_hit_region(const fw_rig_t *rig, const DollForm *form, int part) {
    if (!form || (unsigned)part >= form->count) {
        return -1;
    }
    return avatar_region(rig, fw_rig_joint(rig, form->names[part]));
}

int doll_pick(const fw_rig_t *rig, const DollForm *form, const fw_surface_hit_t *hit, int *part) {
    int picked = form && hit->distance ? fw_ragdoll_pick_part(form->binding, hit) : -1;
    if (part) {
        *part = picked;
    }
    return doll_hit_region(rig, form, picked);
}

fw_ragdoll_scene_t *floor_world(fw_alloc_t *level) {
    fw_ragdoll_config_t config = {.capacity = LC_PLAYERS + LC_FRAGMENTS + LC_REGION_COUNT + 1,
                                  .max_static = 1,
                                  .gravity = {0, -9.81f, 0},
                                  .iterations = 16,
                                  .substeps = 3};
    fw_ragdoll_scene_t *world =
        level ? fw_ragdoll_create_in_level(level, config) : fw_ragdoll_create(config);
    fw_shape_t floor = {.type = FW_COLLIDER_BOX, .center = {0, -.1f, 0}, .size = {300, .2f, 300}};
    if (world && !fw_ragdoll_add_static(world, floor)) {
        fw_ragdoll_destroy(world);
        return NULL;
    }
    return world;
}

// The arena and its form cache live exactly as long as the borrowed skeletons.
void dolls_clear(Ragdolls *d) {
    if (d->level && d->world) {
        fw_ragdoll_clear(d->world);
    } else if (d->world) {
        fw_ragdoll_destroy(d->world);
    }
    if (d->arena) {
        fw_alloc_release(d->arena);
    }
    *d = (Ragdolls){0};
}

const DollForm *doll_form(Ragdolls *d, const fw_rig_t *rig, unsigned player, unsigned missing, int branch) {
    if (!rig || player >= LC_PLAYERS || missing >= BODY_LAYOUTS || branch >= LC_REGION_COUNT) {
        return NULL;
    }
    unsigned key = branch < 0 ? missing : BODY_LAYOUTS + (unsigned)branch;
    DollForm **slot = &d->forms[player][key];
    if (!*slot) {
        if (!d->arena) {
            d->arena = fw_alloc_create("ragdoll layouts", 16u << 20, 0);
            if (!d->arena) {
                return NULL;
            }
        }
        DollForm *form = *slot = fw_alloc_push_struct(d->arena, DollForm);
        *form = (DollForm){0};
        const char *error = bind_body(rig, d->arena, form, missing, branch);
        if (error) {
            fprintf(stderr, "Ragdoll for player %u (layout %u): %s\n", player, key, error);
        }
    }
    return (*slot)->binding ? *slot : NULL;
}

static void retire(Ragdolls *d, unsigned index) {
    fw_ragdoll_remove(d->world, d->limb[index].id);
    --d->count;
    memmove(d->limb + index, d->limb + index + 1, (d->count - index) * sizeof(Limb));
}

// Both halves are released from the same uncollapsed pose. For a moving
// body the previous fixed sample also transfers linear and angular motion.
bool doll_change(Ragdolls *d, Doll *body, const fw_rig_t *rig, unsigned player, const LcScene *scene,
                 const fw_pose_t *pose, const fw_pose_t *previous, fw_alloc_t *scratch) {
    unsigned missing = scene->hidden[player] & (BODY_LAYOUTS - 1);
    LcSeparation cut = scene->separation[player];
    bool falling = (scene->falling & (1u << player)) != 0;
    LcVec velocity = scene->fallVelocity[player];
    cut.regions &= missing & ~body->missing;
    bool live = body->id.value != 0;
    if (!cut.regions && (!falling || (live && body->missing == missing))) {
        if (!falling && live) {
            fw_ragdoll_remove(d->world, body->id);
            *body = (Doll){0};
        }
        body->missing = missing;
        return true;
    }
    // Hold the old body until the new torso and all new branches are valid.
    if (!d->world) {
        d->world = d->level ? history_physics(d->level) : floor_world(NULL);
        if (!d->world) {
            return false;
        }
    }
    fw_model_instance_t inst;
    if (live && d->level) {
        // Level scenes have no renderer-side rig. Re-cut from both physics
        // samples with the host binding so branch velocity is preserved.
        fw_ragdoll_snapshot_t sample;
        if (!body->form || !fw_ragdoll_scene_snapshot(&sample, d->world, body->id, 0)) {
            return false;
        }
        previous = fw_ragdoll_snapshot_pose(&sample, body->form->binding, scratch, &inst);
        if (!fw_ragdoll_scene_snapshot(&sample, d->world, body->id, 1)) {
            return false;
        }
        pose = fw_ragdoll_snapshot_pose(&sample, body->form->binding, scratch, &inst);
    } else if (live) {
        previous = fw_ragdoll_pose(d->world, body->id, 0, scratch, &inst);
        pose = fw_ragdoll_pose(d->world, body->id, 1, scratch, &inst);
    }
    if (!pose) {
        return false;
    }
    // The velocity specified by the game is a hit, independent of the
    // linear and angular motion Fieldwork derives from the previous pose.
    // Re-cutting a live body must not apply that hit a second time.
    fw_vec3_t hit = live ? fw_vec3(0, 0, 0) : fw_vec3(velocity.x, velocity.y, velocity.z);
    fw_ragdoll_spawn_t spawn = {
        .pose = pose, .previous_pose = previous, .dt = FW_TICK_DT, .impact.velocity = hit};
    Doll next = {.missing = missing};
    Limb pieces[LC_REGION_COUNT] = {0};
    unsigned n = 0;
    if (falling) {
        next.form = doll_form(d, rig, player, missing, -1);
        if (!next.form) {
            return false;
        }
        spawn.rig = next.form->binding;
        if (fw_ragdoll_spawn(d->world, &spawn, &next.id) != FW_RAGDOLL_OK) {
            return false;
        }
    }
    for (unsigned r = 0; r < LC_REGION_COUNT; ++r) {
        if (!(cut.regions & (1u << r))) {
            continue;
        }
        const DollForm *form = doll_form(d, rig, player, 0, r);
        if (!form) {
            goto fail;
        }
        LcVec v = cut.velocity[r];
        spawn.rig = form->binding;
        spawn.impact.velocity = fw_add(hit, fw_vec3(v.x, v.y, v.z));
        Limb *p = pieces + n;
        p->player = player;
        p->region = r;
        if (fw_ragdoll_spawn(d->world, &spawn, &p->id) != FW_RAGDOLL_OK) {
            goto fail;
        }
        ++n;
        fw_vec3_t at;
        if (!fw_ragdoll_center(d->world, p->id, &at)) {
            goto fail;
        }
        p->origin = (LcVec){at.x, at.y, at.z};
    }
    if (live) {
        fw_ragdoll_remove(d->world, body->id);
    }
    *body = next;
    for (unsigned i = 0; i < n; ++i) {
        if (d->count == LC_FRAGMENTS) {
            retire(d, 0);
        }
        d->limb[d->count++] = pieces[i];
    }
    return true;
fail:
    if (next.id.value) {
        fw_ragdoll_remove(d->world, next.id);
    }
    for (unsigned j = 0; j < n; j++) {
        fw_ragdoll_remove(d->world, pieces[j].id);
    }
    return false;
}

// The shared floor is y=0. Use the lowest point of the current world-space
// colliders, including the rotation of the feet and the ends of capsules.
static fw_vec3_t bottom(const fw_shape_t *shape) {
    fw_vec3_t p = shape->center;
    if (shape->type == FW_COLLIDER_BOX) {
        float size[] = {shape->size.x, shape->size.y, shape->size.z};
        for (unsigned j = 0; j < 3; ++j) {
            fw_vec3_t axis = shape->axes[j];
            if (fabsf(axis.y) > .001f) {
                p = fw_sub(p, fw_scale(axis, copysignf(.5f * size[j], axis.y)));
            }
        }
    } else if (shape->type == FW_COLLIDER_CAPSULE) {
        fw_vec3_t axis = shape->axes[1];
        float half = .5f * shape->capsule.height - shape->capsule.radius;
        p = fw_sub(p, fw_scale(axis, copysignf(half, axis.y)));
        p.y -= shape->capsule.radius;
    } else {
        p.y -= shape->radius;
    }
    return p;
}

float doll_pose_floor(const fw_ragdoll_rig_t *rig, const fw_pose_t *pose) {
    fw_shape_t shapes[FW_RAGDOLL_PARTS];
    unsigned count = fw_ragdoll_pose_shapes(rig, pose, shapes, ARRAY(shapes));
    float y = INFINITY;
    for (unsigned i = 0; i < count && i < ARRAY(shapes); ++i) {
        y = fminf(y, bottom(shapes + i).y);
    }
    return y;
}

void doll_drag(Ragdolls *d, fw_ragdoll_id_t id, SandDrag *drag, const LcSand *sand) {
    if (!(sand->width > 0)) {
        return;
    }
    fw_debris_shape_t shapes[FW_RAGDOLL_PARTS];
    unsigned count = fw_ragdoll_shapes(d->world, id, shapes, ARRAY(shapes));
    for (unsigned i = 0; i < count && i < ARRAY(shapes); ++i) {
        unsigned *cursor = &drag->cursor[i];
        fw_vec3_t point = bottom(&shapes[i].shape);
        if (fabsf(point.y - sand->center.y) > .035f) {
            *cursor = 0;
            continue;
        }
        LcXZ at = {point.x, point.z}, from = at;
        if (*cursor && d->tracks.sequence - *cursor < LC_SAND_TRACKS) {
            const LcSandTrack *last = &d->tracks.ring[(*cursor - 1) % LC_SAND_TRACKS];
            LcXZ p = {sand->center.x + .01f * last->bx, sand->center.z + .01f * last->bz};
            float gap = lc_dist(p, at);
            if (gap < .065f) {
                continue; // A sleeping body should not refresh the sand every tick.
            }
            if (gap < .85f) {
                from = p;
            }
        }
        lc_sand_track(sand, &d->tracks, cursor, sand->tick, LC_TRACK_DRAG, from, at);
    }
}

static void bleed(Ragdolls *d, Limb *p, LcScene *scene, unsigned tick) {
    fw_vec3_t at;
    if (!fw_ragdoll_center(d->world, p->id, &at)) {
        return;
    }
    float turn = atan2f(at.x - p->origin.x, at.z - p->origin.z);
    if (p->age == 1) {
        lc_mark(&d->stains, tick, LC_BLOOD_SPRAY, (LcVec){p->origin.x, 0, p->origin.z}, .54f, turn);
    }
    fw_debris_shape_t shapes[FW_RAGDOLL_PARTS];
    unsigned count = fw_ragdoll_shapes(d->world, p->id, shapes, ARRAY(shapes));
    fw_vec3_t low = fw_vec3(0, INFINITY, 0);
    for (unsigned i = 0; i < count && i < ARRAY(shapes); i++) {
        fw_vec3_t pt = bottom(&shapes[i].shape);
        if (pt.y < low.y) {
            low = pt;
        }
    }
    // A small tolerance covers the solver's resting separation.
    if (low.y <= .009f) {
        p->landed = true;
        LcVec spot = {low.x, 0, low.z};
        lc_mark(&d->stains, tick, LC_BLOOD_SPRAY, spot, .81f, turn);
        lc_mark(&d->stains, tick, LC_BLOOD_POOL, spot, p->region == LC_HEAD ? .71f : .59f, turn);
    } else if (p->age % 7 == 0 && p->age <= 21) {
        lc_mark(&d->stains, tick, LC_BLOOD_DROPS, (LcVec){at.x, 0, at.z}, .32f, turn + p->age * .19f);
    }
    if (p->age == 1 || p->age % 6 == 0 || p->landed) {
        lc_burst(scene, LC_BLOOD, at.x, at.y, at.z, 0xb70b1a, tick * 37u + p->player * 5 + p->region);
    }
}

void dolls_step(Ragdolls *d, LcScene *s, unsigned tick) {
    fw_ragdoll_step(d->world);
    for (unsigned j = 0; j < d->count;) {
        Limb *p = &d->limb[j];
        if (++p->age > 10 * RATE) {
            retire(d, j);
            continue;
        }
        doll_drag(d, p->id, &p->drag, &s->sand);
        if (s->bloodyCuts && !p->landed) {
            bleed(d, p, s, tick);
        }
        ++j;
    }
}

// Append the solved branches after any manually posed fragments. A frame
// keeps their slots aligned even when an older limb expires or is evicted.
void dolls_publish(const Ragdolls *d, LcScene *s, FallFrame *frame, unsigned tick) {
    memset(frame->limb, 0, sizeof frame->limb);
    s->markTick = tick;
    s->marks = d->stains;
    if (s->sand.width) {
        s->bodyTracks = d->tracks;
    }
    for (unsigned j = d->count; j && s->fragments < LC_FRAGMENTS; --j) {
        const Limb *limb = d->limb + j - 1;
        fw_ragdoll_snapshot_t *pose = frame->limb + s->fragments;
        if (fw_ragdoll_scene_snapshot(pose, d->world, limb->id, 1)) {
            fw_vec3_t at = pose->parts[0].position;
            lc_fragment(s, limb->player, limb->region, (LcVec){at.x, at.y, at.z}, 0, 0);
        }
    }
}

fw_pose_t *doll_limb_pose(const Ragdolls *d, const FallFrame *frame, const LcScene *s, unsigned index,
                          fw_alloc_t *scratch, fw_model_instance_t *inst) {
    const LcFragment *piece = s->fragment + index;
    const fw_ragdoll_snapshot_t *pose = frame->limb + index;
    if (!pose->count || piece->region >= LC_REGION_COUNT || piece->player >= LC_PLAYERS) {
        return NULL;
    }
    const DollForm *form = d->forms[piece->player][BODY_LAYOUTS + piece->region];
    return form ? fw_ragdoll_snapshot_pose(pose, form->binding, scratch, inst) : NULL;
}
