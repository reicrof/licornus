#pragma once
#include "host.h"
#include <fieldwork/cage.h>
#include <fieldwork/secondary.h>

typedef struct {
    fw_vec3_t origin, axis[3];
} SecondaryFrame;
typedef struct {
    fw_cage_binding_t cage[2];
    fw_vec3_t influence_gradient[2];
    float influence[2], bind_scale;
} SecondaryCageBinding;
typedef struct {
    fw_secondary_particle_t particle[FW_SECONDARY_PARTICLES];
    fw_secondary_distance_t link[FW_SECONDARY_DISTANCES];
    fw_secondary_volume_t volume[FW_SECONDARY_VOLUMES];
    fw_secondary_rig_t rig;
    fw_secondary_state_t state;
    fw_secondary_target_t target[FW_SECONDARY_PARTICLES];
    fw_cage_t field[2];
    fw_vec3_t rest[FW_SECONDARY_PARTICLES];
    fw_vec3_t length_axis;
    fw_vec3_t joint_rest[64], attachment_position, helper_anchor[64];
    int helper_cluster[64];
    SecondaryFrame frame[64];
    float orientation[4], inverse[4];
    unsigned attachment, joints, clusters, per_cluster;
    bool female, active, evaluate_surface;
    float size, gravity, side, strain, peak, min_volume;
    unsigned support;
    fw_deform_vertex_t *surface;
    fw_vec3_t *surface_before, *surface_delta, *surface_rest;
    SecondaryCageBinding *surface_binding;
    float binding_error, end_mass_ratio, middle_drop, end_drop;
    float minimum_middle_drop, root_drift, moving_mass;
    unsigned free_points;
    float *surface_weight;
    unsigned *surface_group;
    const unsigned char *surface_indices;
    const unsigned char *reference_body;
    unsigned surface_count, surface_index_count, limited;
    bool mapped;
    bool profile;
    uint64_t solve_ns, surface_ns;
} SecondaryCage;

bool secondary_cage_init(SecondaryCage *, const fw_rig_t *, fw_alloc_t *, bool female);
void secondary_cage_reset(SecondaryCage *);
bool secondary_cage_step(SecondaryCage *, const fw_pose_t *, const fw_secondary_capsule_t *,
                         unsigned colliders, float dt, float size, float gravity, float side,
                         unsigned support);
bool secondary_cage_deform(void *, const fw_deform_vertex_t *, fw_vec3_t *, fw_vec3_t *);
// Exact world-space displacement of a bind vertex, also used by cloth probes.
bool secondary_cage_displacement(const SecondaryCage *, const fw_deform_vertex_t *, fw_vec3_t *);

bool secondary_cage_bind_surface(SecondaryCage *, const unsigned char *, unsigned vertices,
                                 const unsigned char *indices, unsigned index_count, float size,
                                 const unsigned char *reference_body);
void secondary_cage_release(SecondaryCage *);
