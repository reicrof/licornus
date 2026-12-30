#include "studio.h"

void studio_end_physics(Studio *s) {
    studio_clear_recovery(s);
    s->origin = (fw_model_instance_t){.scale = 1};
    if (s->shapePreview) {
        fw_ragdoll_destroy(s->shapePreview);
    }
    s->shapePreview = NULL;
    s->shapeCount = s->attached = 0;
    dolls_clear(&s->dolls);
    s->actor = (Doll){0};
    s->hitLimb = (fw_ragdoll_id_t){0};
    s->hitName = NULL;
    s->falling = s->drop = s->kick = s->aiming = false;
    s->cut = s->tools.open = false;
    s->aim.valid = false;
    s->simulated = s->markerTicks = 0;
    s->stepCredit = 0;
    s->animatedStep = false;
    s->focus = fw_vec3(0, .66f, 0);
}

// Only the joint mapping is needed for aiming. The world starts on release.
bool studio_bind_physics(Studio *s, const fw_rig_t *rig) {
    s->actor.form = doll_form(&s->dolls, rig, 0, s->actor.missing, -1);
    if (s->actor.form) {
        return true;
    }
    SET(s->notice, "Could not bind this physical rig");
    s->error = true;
    return false;
}

// Store the actual skin contact relative to the selected body. A closest-body
// query could attach the mark to the torso when the arm crosses the chest.
static fw_ragdoll_id_t hit_body(const Studio *s) { return s->hitLimb.value ? s->hitLimb : s->actor.id; }

static bool hit_pose(Studio *s, fw_body_pose_t *body) {
    fw_ragdoll_snapshot_t snap;
    if (!fw_ragdoll_scene_snapshot(&snap, s->dolls.world, hit_body(s), 1) || s->hitPart >= snap.count) {
        return false;
    }
    *body = snap.parts[s->hitPart];
    return true;
}

void studio_physics_tick(App *a, const fw_pose_t *previous) {
    Studio *s = a->studio;
    LcScene *scene = &a->scene;
    scene->bloodyCuts = s->actor.missing != 0;
    scene->hidden[0] = s->actor.missing;
    if (s->markerTicks) {
        s->markerTicks--;
    }
    if (s->cut || (!s->falling && (s->drop || (s->kick && !s->hitLimb.value)))) {
        if (s->cut) {
            LcVec kick = {s->impulse.x, 2.1f, s->impulse.z};
            lc_detach(scene, 0, s->region, lc_cut_launch(s->region, 0, kick, 1.55f));
        }
        s->drop = s->cut = false;
        s->aim.valid = false;
        lc_fall(scene, 0, (LcVec){0});
        if (!doll_change(&s->dolls, &s->actor, a->avatar->rig, 0, scene, s->pose, previous, s->scratch)) {
            s->kick = false;
            SET(s->notice, "Could not release this pose. Try another frame.");
            s->error = true;
        } else {
            s->falling = true;
            s->rise.active = s->rise.requested = false;
        }
        scene->hidden[0] = s->actor.missing;
        scene->bloodyCuts = s->actor.missing != 0;
    }
    bool started = s->rise.requested && studio_begin_recovery(a);
    if (!s->dolls.world) {
        return;
    }
    // The animation playhead is the release frame. Keep a separate fixed-tick
    // offset so a very short clip can still play out a complete fall.
    if (s->playing && !started) {
        s->stepCredit += s->speed;
    }
    if (s->kick) {
        fw_body_pose_t body;
        if (hit_pose(s, &body)) {
            float *q = body.rotation;
            float inverse[] = {-q[0], -q[1], -q[2], q[3]};
            s->localHit = fw_quat_rotate(inverse, fw_sub(s->contact, body.position));
            s->markerTicks = RATE * 3 / 2;
        }
        if (!fw_ragdoll_push_part(s->dolls.world, hit_body(s), s->hitPart, s->impulse, s->contact)) {
            SET(s->notice, "Could not push %s", s->hitName ? s->hitName : "body");
            s->error = true;
            s->markerTicks = 0;
        }
        s->kick = false;
    }
    while (s->stepCredit >= 1) {
        s->aim.valid = false;
        dolls_step(&s->dolls, scene, ++s->simulated);
        s->stepCredit -= 1;
        if (s->rise.active) {
            s->rise.elapsed += FW_TICK_DT;
            s->animatedStep = true;
            s->focus = fw_lerp(s->focus, fw_add(s->rise.root.position, fw_vec3(0, .66f, 0)), .14f);
        }
        fw_vec3_t center;
        if (fw_ragdoll_center(s->dolls.world, s->actor.id, &center)) {
            s->focus.x = center.x;
            s->focus.z = center.z;
            s->focus.y += .14f * (fmaxf(.29f, center.y - .14f) - s->focus.y);
        }
    }
    fw_body_pose_t body;
    if (s->markerTicks && hit_pose(s, &body)) {
        s->contact = fw_add(body.position, fw_quat_rotate(body.rotation, s->localHit));
    }
    if (s->actor.missing) {
        dolls_publish(&s->dolls, scene, &a->fallFrame, s->simulated);
    }
    if (s->rise.active) {
        s->pose = studio_recovery_pose(a, s->rise.elapsed, &s->instance);
        if (s->rise.elapsed >= LC_RECOVERY_SECONDS) {
            s->time = studio_resume_time(s, s->rise.elapsed);
            s->rise.active = false;
            if (!s->loop && s->time >= s->duration) {
                s->playing = false;
            }
        }
    } else if (s->falling) {
        s->pose = fw_ragdoll_pose(s->dolls.world, s->actor.id, 1, s->scratch, &s->instance);
    }
}
