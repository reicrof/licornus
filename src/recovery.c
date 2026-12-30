#include "recovery.h"
#include "ragdolls.h"
#include <float.h>

const char *const recovery_clips[RECOVERY_CLIPS] = {"recover_stomach", "recover_back", "recover_side_l",
                                                    "recover_side_r"};

bool recovery_choose(RecoveryChoice *out, const Binding *const clips[RECOVERY_CLIPS],
                     const fw_pose_t *source, fw_model_instance_t destination, unsigned missing,
                     fw_alloc_t *scratch) {
    if (!out || !clips || !source || !scratch) {
        return false;
    }
    // The trunk decides the lying direction. Limbs refine the fit without
    // letting a thrown arm make a face-down body choose a face-up get-up.
    static const struct {
        const char *joint;
        float position, orientation;
        unsigned region;
    } points[] = {{"Hips", 1, 3, 0},
                  {"Chest", 2, 4, 0},
                  {"Head", 1, .15f, 1u << LC_HEAD},
                  {"LeftFoot", .6f, 0, 1u << LC_LEFT_LEG},
                  {"RightFoot", .6f, 0, 1u << LC_RIGHT_LEG},
                  {"LeftHand", .3f, 0, 1u << LC_LEFT_ARM},
                  {"RightHand", .3f, 0, 1u << LC_RIGHT_ARM}};
    RecoveryChoice best = {0};
    float error = FLT_MAX;
    for (unsigned i = 0; i < RECOVERY_CLIPS; ++i) {
        const Binding *b = clips[i];
        if (!b || !b->clip) {
            continue;
        }
        int anchor = fw_rig_joint(b->rig, "Hips");
        fw_recovery_feature_t features[sizeof points / sizeof *points];
        unsigned count = 0;
        for (unsigned j = 0; j < sizeof points / sizeof *points; ++j) {
            int joint = fw_rig_joint(b->rig, points[j].joint);
            if (joint >= 0 && !(missing & points[j].region)) {
                features[count++] =
                    (fw_recovery_feature_t){joint, points[j].position, points[j].orientation};
            }
        }
        fw_alloc_tmp_t temp = fw_alloc_tmp_begin(scratch);
        fw_model_instance_t root = {.scale = destination.scale, .position.y = destination.position.y};
        fw_pose_t *entry = clip_pose(b, 0, false, root, scratch);
        fw_recovery_alignment_t fit;
        if (anchor >= 0 && fw_recovery_align(source, entry, anchor, features, count, &fit) &&
            fit.error < error) {
            root.yaw = fit.yaw;
            root.position = fw_add(root.position, fit.translation);
            best = (RecoveryChoice){i + 1, root};
            error = fit.error;
        }
        fw_alloc_tmp_end(&temp);
    }
    *out = best;
    return best.clip != 0;
}

static float ease(float t) {
    t = lc_clamp(t, 0, 1);
    return t * t * (3 - 2 * t);
}

bool recovery_capture(CharacterRecovery *r, const fw_pose_t *source, const fw_pose_t *previous,
                      const fw_pose_t *target, const fw_ragdoll_rig_t *support, float dt, float start,
                      RecoveryChoice choice) {
    CharacterRecovery next = {0};
    if (!r || !target || !isfinite(start) || start < 0 || start >= LC_RECOVERY_SECONDS ||
        !fw_pose_transition_capture(&next.transition, next.joints, JOINTS,
            (fw_pose_transition_desc_t){.source = source, .previous = previous, .target = target, .dt = dt,
                .duration = fminf(choice.clip ? .32f : .55f, LC_RECOVERY_SECONDS - start)})) {
        return false;
    }
    next.sourceFloor = support ? doll_pose_floor(support, source) : 0;
    if (!isfinite(next.sourceFloor)) {
        return false;
    }
    next.start = start;
    next.choice = choice;
    *r = next;
    return true;
}

fw_pose_t *recovery_pose(const CharacterRecovery *r, const Binding *motion, fw_pose_t *target,
                         fw_model_instance_t root, float elapsed, fw_alloc_t *scratch,
                         fw_model_instance_t *instance, const fw_ragdoll_rig_t *support) {
    if (!target || !isfinite(elapsed) || elapsed < 0) {
        return NULL;
    }
    float targetFloor = support ? doll_pose_floor(support, target) : 0;
    fw_pose_t *pose = target;
    fw_model_instance_t body = root;
    // A missing clip or a game-selected crawl goes directly to the supplied
    // destination. Neither case requires a standing posture as an intermediate.
    if (motion && motion->clip && elapsed < LC_RECOVERY_SECONDS) {
        if (r && r->choice.clip) {
            // Keep the initial support contacts near the fallen body, then
            // gradually meet the game-owned destination while rising.
            float u = ease((elapsed / CHARACTER_RISE_SECONDS - .30f) / .70f);
            body.position = fw_lerp(r->choice.entry.position, root.position, u);
            float turn = atan2f(sinf(root.yaw - r->choice.entry.yaw), cosf(root.yaw - r->choice.entry.yaw));
            body.yaw = r->choice.entry.yaw + u * turn;
        }
        float time = lc_clamp(elapsed / CHARACTER_RISE_SECONDS, 0, 1) * motion->clip->duration;
        pose = clip_pose(motion, time, false, body, scratch);
        if (!pose) {
            return NULL;
        }
        float exit = lc_clamp((elapsed - CHARACTER_RISE_SECONDS) / CHARACTER_RETURN_SECONDS, 0, 1);
        if (exit > 0 && !fw_ragdoll_recover(pose, target, exit * exit * (3 - 2 * exit))) {
            return NULL;
        }
    }
    if (r && r->transition.count &&
        !fw_pose_transition_apply(&r->transition, r->joints, JOINTS, fmaxf(0, elapsed - r->start), pose)) {
        return NULL;
    }
    // Licornus owns a flat cosmetic floor. Prevent interpolated limbs from
    // entering it and injecting a large collision impulse on interruption.
    // Preserve the exact entry and destination, including their small contact
    // tolerances. The engine only supplies evaluated collider geometry.
    if (support && r && r->transition.count) {
        float u = lc_clamp((elapsed - r->start) / r->transition.duration, 0, 1);
        float w = u * u * (3 - 2 * u);
        float floor = (1 - w) * fminf(0, r->sourceFloor) + w * fminf(0, targetFloor);
        float lowest = doll_pose_floor(support, pose);
        if (!isfinite(lowest) || !isfinite(targetFloor)) {
            return NULL;
        }
        float lift = fmaxf(0, floor - lowest);
        if (lift > 0 && !fw_pose_transform(pose, (fw_part_pose_t){.origin = {0, lift / root.scale, 0},
                                                                  .x = {1, 0, 0},
                                                                  .y = {0, 1, 0},
                                                                  .z = {0, 0, 1}})) {
            return NULL;
        }
    }
    if (instance) {
        *instance = body;
    }
    return pose;
}
