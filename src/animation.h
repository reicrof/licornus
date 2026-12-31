#pragma once
#include <fieldwork/ik.h>
#include <stdbool.h>
#include <stdint.h>
#define JOINTS 256
#define SAMPLES 48
typedef struct {
    char name[64], parent[64];
    float q[SAMPLES][4]; // XYZW rotation, or XYZ local translation.
    bool translation;
} Track;
typedef struct {
    float duration;
    unsigned frames, count;
    Track *tracks;
    char name[48], owner[48];
    bool warned;
} Clip;
typedef struct {
    const fw_rig_t *rig;
    const fw_motion_t *motion;
    fw_rotation_track_t *tracks;
    unsigned rotations; // Translation bindings follow the packed rotation bindings.
    const Clip *clip;
} Binding;
void *lc_read(const char *, size_t *);
bool clip_load(Clip *, const char *, const char *, const char *);
bool clip_validate(const Clip *, const fw_rig_t *, char *, size_t);
bool clip_bind(Binding *, Clip *, const fw_rig_t *, const fw_motion_t *);
fw_pose_t *upper_pose(const Binding *, float, const Binding *, float, float, fw_model_instance_t,
                      fw_alloc_t *);
fw_pose_t *clip_pose(const Binding *, float, bool, fw_model_instance_t, fw_alloc_t *);
const fw_skin_pose_t *clip_sample(const Binding *, float, fw_model_instance_t, fw_alloc_t *);
