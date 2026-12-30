#pragma once
#include "animation.h"
#include "character_motion.h"
#include <fieldwork/recovery.h>
#include <fieldwork/ragdoll.h>

enum { RECOVERY_CLIPS = 4 };
extern const char *const recovery_clips[RECOVERY_CLIPS];
// Stored with the physical source for rewind/review. Zero means direct blend.
typedef struct {
    unsigned clip;
    fw_model_instance_t entry;
} RecoveryChoice;

bool recovery_choose(RecoveryChoice *, const Binding *const clips[RECOVERY_CLIPS], const fw_pose_t *source,
                     fw_model_instance_t destination, unsigned missing, fw_alloc_t *scratch);

// Host-owned clip bindings stay outside this value-only transition. The same
// sampler serves Studio, live games, picking, interrupted falls and review.
typedef struct {
    fw_pose_transition_t transition;
    fw_pose_transition_joint_t joints[JOINTS];
    float start, sourceFloor;
    RecoveryChoice choice;
} CharacterRecovery;

bool recovery_capture(CharacterRecovery *, const fw_pose_t *source, const fw_pose_t *previous,
                      const fw_pose_t *initial_target, const fw_ragdoll_rig_t *support, float dt,
                      float start, RecoveryChoice choice);
fw_pose_t *recovery_pose(const CharacterRecovery *, const Binding *motion, fw_pose_t *target,
                         fw_model_instance_t root, float elapsed, fw_alloc_t *scratch,
                         fw_model_instance_t *instance, const fw_ragdoll_rig_t *support);
