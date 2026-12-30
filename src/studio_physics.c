#include "studio.h"
#include "body_physics.h"

void studio_end_physics(Studio *s) {
    if (s->world) {
        fw_ragdoll_destroy(s->world);
    }
    s->world = NULL;
    s->falling = s->drop = s->kick = false;
    s->body = (fw_ragdoll_id_t){0};
    s->focus = fw_vec3(0, .66f, 0);
    if (s->physics) {
        fw_alloc_reset(s->physics);
    }
}

// Fit preview colliders to the actual skeleton in hierarchy order. Unsimulated
// helper joints and digits follow their nearest physical parent in Fieldwork.
static const char *fit(Studio *s, const fw_rig_t *rig, const fw_ragdoll_rig_t **binding) {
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
            fw_ragdoll_part_t p;
            if (!body_physics_part(rig, k, &p)) {
                continue;
            }
            p.parent = attached[k] < 0 ? FW_RAGDOLL_NO_PARENT : (unsigned)attached[k];
            if (used == FW_RAGDOLL_PARTS) {
                return "Too many physical parts";
            }
            attached[k] = used;
            parts[used++] = p;
        }
        if (!progress) {
            break;
        }
    }
    if (used < 2) {
        return "This rig has no articulated preview";
    }
    return fw_ragdoll_bind(rig, &(fw_ragdoll_desc_t){parts, used}, s->physics, binding);
}

static const char *spawn(Studio *s, const fw_rig_t *rig) {
    if (!s->pose) {
        return "Select a valid pose first";
    }
    const fw_ragdoll_rig_t *binding = NULL;
    const char *err = fit(s, rig, &binding);
    if (err) {
        return err;
    }
    s->world = fw_ragdoll_create((fw_ragdoll_config_t){
        .capacity = 1, .max_static = 1, .gravity = {0, -9.81f, 0}, .iterations = 16, .substeps = 3});
    fw_shape_t floor = {.type = FW_COLLIDER_BOX, .center = {0, -.1f, 0}, .size = {180, .2f, 180}};
    if (!s->world || !fw_ragdoll_add_static(s->world, floor)) {
        return "Could not create preview floor";
    }
    fw_ragdoll_spawn_t drop = {
        .rig = binding, .pose = s->pose, .dt = FW_TICK_DT, .fallback_velocity = {0, 0, -.42f}};
    if (fw_ragdoll_spawn(s->world, &drop, &s->body) != FW_RAGDOLL_OK) {
        return "Cannot release pose";
    }
    s->falling = true;
    s->playing = false;
    return NULL;
}
void studio_physics_tick(Studio *s, const fw_rig_t *rig) {
    if (!s->falling && (s->drop || s->kick)) {
        s->drop = false;
        const char *err = spawn(s, rig);
        if (err) {
            SET(s->notice, "%s", err);
            s->error = true;
            studio_end_physics(s);
            return;
        }
    }
    if (!s->falling) {
        return;
    }
    fw_vec3_t center;
    if (s->kick && fw_ragdoll_center(s->world, s->body, &center)) {
        // A small off-centre impulse on the upper body creates visible spin.
        fw_vec3_t point = fw_add(center, fw_vec3(.06f, .22f, 0));
        fw_vec3_t impulse = fw_vec3(32 * cosf(s->yaw), 86, 32 * sinf(s->yaw));
        if (!fw_ragdoll_push(s->world, s->body, impulse, point)) {
            SET(s->notice, "Could not push the selected pose");
            s->error = true;
        }
        s->kick = false;
    }
    fw_ragdoll_step(s->world);
    s->pose = fw_ragdoll_pose(s->world, s->body, 1, s->scratch, &s->instance);
    if (fw_ragdoll_center(s->world, s->body, &center)) {
        s->focus.x = center.x;
        s->focus.z = center.z;
        s->focus.y += .14f * (fmaxf(.29f, center.y - .14f) - s->focus.y);
    }
}
