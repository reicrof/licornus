#pragma once
#include "host.h"
#include "body_physics.h"

typedef struct {
    const fw_rig_t *rig;
    fw_alloc_t *scratch;
    const fw_ragdoll_rig_t *full, *head;
    fw_ragdoll_part_t parts[FW_RAGDOLL_PARTS];
    unsigned count;
} BodyPhysicsProbe;

static bool body_physics_check_head(const BodyPhysicsProbe *probe) {
    const fw_rig_t *rig = probe->rig;
    fw_ragdoll_scene_t *world = NULL;
    bool ok = false;
    world = fw_ragdoll_create((fw_ragdoll_config_t){.capacity = 1, .substeps = 3, .iterations = 16});
    const fw_ragdoll_rig_t *head = probe->head;
    fw_pose_t *pose = fw_pose_sample(rig, (fw_model_instance_t){.scale = 1}, probe->scratch);
    fw_ragdoll_id_t id;
    fw_debris_shape_t shape;
    if (!world || !head || !pose ||
        fw_ragdoll_spawn(world, &(fw_ragdoll_spawn_t){.rig = head, .pose = pose}, &id) != FW_RAGDOLL_OK ||
        fw_ragdoll_shapes(world, id, &shape, 1) != 1 || shape.shape.type != FW_COLLIDER_SPHERE) {
        goto done;
    }
    fw_vec3_t center = shape.shape.center;
    float radius = shape.shape.radius;
    for (unsigned fit = 0; fit < 2; ++fit) {
        char path[80];
        SET(path, "assets/characters/head%u.part", fit);
        size_t bytes;
        unsigned char *data = lc_read(path, &bytes);
        uint32_t vertices = 0;
        if (bytes >= 8) {
            memcpy(&vertices, data, sizeof vertices);
        }
        if (!vertices || vertices > (bytes - 8) / 52) {
            free(data);
            goto done;
        }
        fw_vec3_t lo = {INFINITY, INFINITY, INFINITY}, hi = {-INFINITY, -INFINITY, -INFINITY};
        bool encloses = true;
        for (unsigned i = 0; i < vertices; ++i) {
            fw_vec3_t v;
            memcpy(&v, data + 8 + 52 * i, sizeof v);
            lo = fw_vec3(fminf(lo.x, v.x), fminf(lo.y, v.y), fminf(lo.z, v.z));
            hi = fw_vec3(fmaxf(hi.x, v.x), fmaxf(hi.y, v.y), fmaxf(hi.z, v.z));
            fw_vec3_t delta = fw_sub(v, center);
            // Allow the small nose and ears beyond the skull sphere.
            encloses &= fw_dot(delta, delta) < (radius + .025f) * (radius + .025f);
        }
        free(data);
        fw_vec3_t delta = fw_sub(fw_scale(fw_add(lo, hi), .5f), center);
        if (!encloses || fw_dot(delta, delta) > .005f * .005f || fabsf(center.y + radius - hi.y) > .02f ||
            fabsf(center.y - radius - lo.y) > .02f) {
            goto done;
        }
    }
    // A ten N s hit should move the detached skull at about two m/s.
    // This guards its mass independently of the collider's visual size.
    if (!fw_ragdoll_push_part(world, id, 0, fw_vec3(10, 0, 0), center)) {
        goto done;
    }
    fw_ragdoll_step(world);
    fw_vec3_t after;
    if (!fw_ragdoll_center(world, id, &after)) {
        goto done;
    }
    float speed = (after.x - center.x) / FW_TICK_DT;
    if (speed < 1.7f || speed > 2.3f) {
        goto done;
    }
    fw_ragdoll_clear(world);
    fw_part_pose_t turn = {.origin = {2, 3, -1}, .x = {1.4f, 0, 0}, .y = {0, 0, 1.4f}, .z = {0, -1.4f, 0}};
    pose =
        fw_pose_sample(rig, (fw_model_instance_t){.scale = 1.4f, .position = turn.origin}, probe->scratch);
    fw_part_pose_t rotation = {.x = {1, 0, 0}, .y = {0, 0, 1}, .z = {0, -1, 0}};
    if (!pose || !fw_pose_transform(pose, rotation)) {
        goto done;
    }
    // Intact and severed forms must produce exactly the same head shape.
    for (unsigned branch = 0; branch < 2; ++branch) {
        const fw_ragdoll_rig_t *form = branch ? probe->head : probe->full;
        fw_debris_shape_t shapes[FW_RAGDOLL_PARTS];
        if (!form || fw_ragdoll_spawn(world, &(fw_ragdoll_spawn_t){.rig = form, .pose = pose}, &id) !=
                         FW_RAGDOLL_OK) {
            goto done;
        }
        unsigned n = fw_ragdoll_shapes(world, id, shapes, ARRAY(shapes));
        bool found = false;
        for (unsigned i = 0; i < n; ++i) {
            if (shapes[i].key >= (branch ? 1 : probe->count) ||
                strcmp(branch ? "Head" : probe->parts[shapes[i].key].bone, "Head")) {
                continue;
            }
            fw_vec3_t delta = fw_sub(shapes[i].shape.center, fw_part_point(turn, center));
            found =
                fw_dot(delta, delta) < .000001f && fabsf(shapes[i].shape.radius - 1.4f * radius) < .0001f;
        }
        if (!found) {
            goto done;
        }
        fw_ragdoll_clear(world);
    }
    printf("Head collision: both meshes, rotated/scaled body and detached mass (%.2f m/s) passed\n", speed);
    ok = true;
done:
    fw_ragdoll_destroy(world);
    return ok;
}

static bool body_physics_check_response(const BodyPhysicsProbe *probe) {
    bool ok = false;
    const fw_ragdoll_rig_t *form = probe->full;
    fw_ragdoll_scene_t *world = fw_ragdoll_create((fw_ragdoll_config_t){
        .capacity = 1, .max_static = 1, .gravity = {0, -9.81f, 0}, .iterations = 16, .substeps = 3});
    fw_shape_t floor = {.type = FW_COLLIDER_BOX, .center = {0, -.1f, 0}, .size = {300, .2f, 300}};
    if (!world || !fw_ragdoll_add_static(world, floor)) {
        fw_ragdoll_destroy(world);
        return false;
    }
    fw_pose_t *pose = fw_pose_sample(probe->rig, (fw_model_instance_t){.scale = 1, .position = {0, .6f, 0}},
                                     probe->scratch);
    fw_ragdoll_id_t id;
    fw_vec3_t center;
    if (!form || !world || !pose ||
        fw_ragdoll_spawn(world, &(fw_ragdoll_spawn_t){.rig = form, .pose = pose}, &id) != FW_RAGDOLL_OK ||
        !fw_ragdoll_center(world, id, &center) || center.y - .6f < .8f || center.y - .6f > 1.05f ||
        !fw_ragdoll_push_part(world, id, 0, fw_vec3(18, 0, 12), center)) {
        goto done;
    }
    float gap = 0, drift = 0;
    fw_ragdoll_snapshot_t settled = {0};
    for (unsigned tick = 0; tick < 360; ++tick) {
        fw_ragdoll_step(world);
        fw_ragdoll_snapshot_t sample;
        if (!fw_ragdoll_scene_snapshot(&sample, world, id, 1) || !fw_ragdoll_snapshot_valid(&sample)) {
            goto done;
        }
        for (unsigned i = 1; i < probe->count; ++i) {
            fw_joint_state_t joint;
            if (!fw_ragdoll_joint(world, id, i, &joint)) {
                goto done;
            }
            fw_vec3_t delta = fw_sub(joint.a, joint.b);
            gap = fmaxf(gap, sqrtf(fw_dot(delta, delta)));
            if (tick > 60 &&
                (joint.angle < joint.limits.lower - .12f || joint.angle > joint.limits.upper + .12f ||
                 (joint.limits.swing && joint.swing > joint.limits.cone + .12f))) {
                fprintf(stderr, "Joint outside limits: %s tick %u angle %.3f swing %.3f\n",
                        probe->parts[i].bone, tick, joint.angle, joint.swing);
                goto done;
            }
        }
        if (tick == 299) {
            settled = sample;
        } else if (tick > 299) {
            for (unsigned i = 0; i < sample.count; ++i) {
                fw_vec3_t delta = fw_sub(sample.parts[i].position, settled.parts[i].position);
                drift = fmaxf(drift, sqrtf(fw_dot(delta, delta)));
            }
        }
    }
    if (gap > .025f || drift > .04f || !fw_ragdoll_center(world, id, &center) || center.y > .6f) {
        fprintf(stderr, "Body response: gap %.4f drift %.4f height %.3f\n", gap, drift, center.y);
        goto done;
    }
    printf("Body response: joint limits, %.4f m anchor gap, %.4f m settled drift passed\n", gap, drift);
    ok = true;
done:
    fw_ragdoll_destroy(world);
    return ok;
}

// Bind the same shared definition in a disposable scene. No game, wardrobe,
// severing or rewind state is needed to measure geometry and joint response.
static bool body_physics_check(const fw_rig_t *rig, fw_alloc_t *scratch) {
    unsigned count = fw_rig_joint_count(rig);
    if (!count || count > JOINTS) {
        return false;
    }
    BodyPhysicsProbe probe = {.rig = rig, .scratch = scratch};
    int visited[JOINTS] = {0}, attached[JOINTS] = {0}, head = -1;
    for (unsigned pass = 0; pass < count; ++pass) {
        bool progress = false;
        for (unsigned k = 0; k < count; ++k) {
            int parent = fw_rig_parent(rig, k);
            if (visited[k] || (parent >= 0 && !visited[parent])) {
                continue;
            }
            visited[k] = 1;
            progress = true;
            attached[k] = parent < 0 ? -1 : attached[parent];
            fw_ragdoll_part_t part;
            if (!body_physics_part(rig, k, &part)) {
                continue;
            }
            if (probe.count == FW_RAGDOLL_PARTS) {
                return false;
            }
            part.parent = attached[k] < 0 ? FW_RAGDOLL_NO_PARENT : (unsigned)attached[k];
            attached[k] = probe.count;
            if (!strcmp(part.bone, "Head")) {
                head = (int)probe.count;
            }
            probe.parts[probe.count++] = part;
        }
        if (!progress) {
            break;
        }
    }
    if (head < 0) {
        return false;
    }
    fw_alloc_t *memory = fw_alloc_create("body physics checks", 16u << 20, 0);
    if (!memory) {
        return false;
    }
    bool ok = !fw_ragdoll_bind(rig, &(fw_ragdoll_desc_t){probe.parts, probe.count}, memory, &probe.full) &&
              !fw_ragdoll_bind(rig, &(fw_ragdoll_desc_t){probe.parts + head, 1}, memory, &probe.head) &&
              body_physics_check_head(&probe) && body_physics_check_response(&probe);
    fw_alloc_release(memory);
    return ok;
}
