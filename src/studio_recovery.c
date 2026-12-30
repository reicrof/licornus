#include "studio.h"
#include "character_motion.h"

// Studio and gameplay share clip selection, placement and pose transitions.
void studio_clear_recovery(Studio *s) {
    for (unsigned i = 0; i < RECOVERY_CLIPS; ++i) {
        free(s->rise.motion[i].binding.tracks);
        free(s->rise.motion[i].clip.tracks);
    }
    memset(&s->rise, 0, sizeof s->rise);
}

float studio_resume_time(const Studio *s, float elapsed) {
    float time = s->time + fmaxf(0, elapsed - CHARACTER_RISE_SECONDS);
    return s->duration > 0 ? s->loop ? fmodf(time, s->duration) : fminf(time, s->duration) : 0;
}

bool studio_begin_recovery(App *a) {
    Studio *s = a->studio;
    s->rise.requested = false;
    if (!a->avatars || !s->falling || !s->actor.id.value || s->rise.active) {
        return false;
    }
    Avatar *v = a->avatar;
    const Binding *clips[RECOVERY_CLIPS] = {0};
    for (unsigned i = 0; i < RECOVERY_CLIPS; ++i) {
        Bound *b = s->rise.motion + i;
        // Re-check on each Stand up, never midway through a physical transition.
        StudioMotion entry = {0};
        SET(entry.name, "%s", recovery_clips[i]);
        SET(entry.owner, "licornus");
        SET(entry.path, "assets/animations/%s.clip", entry.name);
        char source[640], why[160];
        const char *path = studio_clip_path(s, &entry, source, false);
        if (!studio_read_motion(b, v, &entry, path, why, sizeof why) && !b->binding.clip) {
            continue;
        }
        clips[i] = &b->binding;
    }
    fw_model_instance_t instance;
    fw_pose_t *source = fw_ragdoll_pose(s->dolls.world, s->actor.id, 1, s->scratch, &instance);
    fw_pose_t *previous =
        s->playing ? fw_ragdoll_pose(s->dolls.world, s->actor.id, 0, s->scratch, &instance) : NULL;
    int hips = fw_rig_joint(v->rig, "Hips");
    fw_vec3_t at;
    fw_model_instance_t root = s->origin;
    fw_pose_t *target = NULL;
    RecoveryChoice choice = {0};
    if (hips >= 0 && fw_pose_point_world(source, hips, fw_vec3(0, 0, 0), &at)) {
        root.position = fw_vec3(at.x, 0, at.z);
        if (recovery_choose(&choice, clips, source, root, s->actor.missing, s->scratch)) {
            root = choice.entry;
        }
        CharacterRecovery entry = {.choice = choice};
        target = studio_animation_pose(s, v, s->time, root);
        target = recovery_pose(&entry, choice.clip ? clips[choice.clip - 1] : NULL, target, root, 0,
                               s->scratch, NULL, s->actor.form->binding);
    }
    if (!target || !recovery_capture(&s->rise.pose, source, previous, target, s->actor.form->binding,
                                     FW_TICK_DT, 0, choice)) {
        SET(s->notice, "Cannot recover this pose. Reset or choose another frame.");
        s->error = true;
        return false;
    }
    s->origin = root;
    s->rise.root = s->origin;
    s->rise.elapsed = 0;
    s->rise.active = true;
    fw_ragdoll_remove(s->dolls.world, s->actor.id);
    s->actor.id = (fw_ragdoll_id_t){0};
    s->falling = s->drop = s->kick = s->cut = s->aiming = s->tools.open = false;
    s->aim.valid = false;
    s->hitLimb = (fw_ragdoll_id_t){0};
    s->markerTicks = 0;
    s->stepCredit = 0;
    s->playing = true;
    s->error = false;
    s->notice[0] = 0;
    return true;
}

fw_pose_t *studio_recovery_pose(App *a, float elapsed, fw_model_instance_t *instance) {
    Studio *s = a->studio;
    fw_pose_t *target = studio_animation_pose(s, a->avatar, studio_resume_time(s, elapsed), s->rise.root);
    unsigned choice = s->rise.pose.choice.clip;
    const Binding *motion = choice ? &s->rise.motion[choice - 1].binding : NULL;
    return recovery_pose(&s->rise.pose, motion, target, s->rise.root, elapsed, s->scratch, instance,
                         s->actor.form->binding);
}
